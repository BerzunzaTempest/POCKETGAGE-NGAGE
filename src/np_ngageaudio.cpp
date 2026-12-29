/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/

#ifdef __cplusplus
extern "C" {
#endif

#include "audio/ngage/SDL_ngageaudio.h"
#include "audio/SDL_sysaudio.h"
#include "SDL_internal.h"

#ifdef __cplusplus
}
#endif

#ifdef SDL_AUDIO_DRIVER_NGAGE

#include "audio/ngage/SDL_ngageaudio.hpp"
/* NP40: back in PocketGage (NP23-NP39 and 1.0-1.53 used SDL's own driver, that
 * makes the whole emulator slower and slower: see DG151 below). This is
 * PicoGage 2.8's version, opened at 8000 Hz.
 *
 * NP20: SDL's N-Gage audio driver with GPFCE's fixes (DG12/DG151, see the
 * comments marked DGxx below). GPFCE's own telemetry is taken out: these
 * stand-ins do nothing. */
#define DG06_AudioMark(msg) ((void)0)
#define dg68_proc(a, b, c, d) ((void)0)
#define dg68_aud(a, b, c, d) ((void)0)

CAudio::CAudio() : CActive(EPriorityStandard), iBufDes(NULL, 0) {}

CAudio *CAudio::NewL(TInt aLatency)
{
    CAudio *self = new (ELeave) CAudio();
    CleanupStack::PushL(self);
    self->ConstructL(aLatency);
    CleanupStack::Pop(self);
    return self;
}

extern "C" {
volatile int np_audRate = 8000;    /* wanted, then the real rate */
volatile int np_audOpen = 0;       /* 1 open, -1 failed */
volatile int np_audErr = 0;        /* error of the 16000 Hz attempt, if any */
/* 2.5.1: the phone's stream was opened once and kept while the emulator was
 * behind another app. When the phone (its menu, key tones, another app) used
 * the sound meanwhile, the game sounded dull on return, until the emulator
 * was closed. Now the game asks to give the stream back when it leaves the
 * front, and to open a new one (16000 Hz and volume asked again) on return.
 * All of it happens in the audio thread, which owns the stream. */
volatile int np_audWant = 1;       /* what the game wants: 1 = a new stream, 0 = none */
volatile int np_audSeq = 0;        /* +1 after each change of np_audWant (so none can be missed) */
volatile int np_audOpens = 0;      /* times it was opened */
volatile int np_audErrs = 0;       /* errors of the phone's stream (not the underflows) */
volatile int np_audLast = 0;       /* the last of them */
volatile int np_audUnder = 0;      /* underflows */
}
static TInt pg_closing = 0;        /* its last notices are not for us */
static TInt pg_retry = 0;          /* ticks (one of the phone's clock, 1/64 s) until it is opened again; 0 = no */
#define PG_RETRY_TICKS 32          /* the phone may still be using the sound: try again every 0.5 s */
static TInt GB_RateCap(int hz)
{
    if (hz == 16000) return TMdaAudioDataSettings::ESampleRate16000Hz;
    return TMdaAudioDataSettings::ESampleRate8000Hz;
}

void CAudio::ConstructL(TInt aLatency)
{
    CActiveScheduler::Add(this);
    User::LeaveIfError(iTimer.CreateLocal());
    iTimerCreated = ETrue;

    iStream = CMdaAudioOutputStream::NewL(*this);
    if (!iStream) {
        SDL_Log("Error: Failed to create audio stream");
        User::Leave(KErrNoMemory);
    }

    iLatency = aLatency;
    iLatencySamples = aLatency * (np_audRate / 1000); // GB06

    // Determine minimum and maximum number of samples to write with one
    // WriteL request.
    iMinWrite = iLatencySamples / 8;
    iMaxWrite = iLatencySamples / 2;

    // Set defaults.
    iState = EStateNone;
    iTimerCreated = EFalse;
    iTimerActive = EFalse;
}

CAudio::~CAudio()
{
    // SDL N-Gage upstream fix: detiene el hilo antes de cerrar el stream.
    // 2.5.1: also with no stream (closed while in the background).
    StopThread();
    pg_closing = 1;
    if (iStream) {
        iStream->Stop();
        // El planificador ya no procesa el callback KErrAbort durante el cierre.
        iState = EStateDone;
        delete iStream;
        iStream = NULL;
    }
}

void CAudio::Start()
{
    if (iStream) {
        // GB06: mono at np_audRate (16000 Hz)
        iStreamSettings.iChannels = TMdaAudioDataSettings::EChannelsMono;
        iStreamSettings.iSampleRate = GB_RateCap(np_audRate);
        iStream->Open(&iStreamSettings);
        iState = EStateOpening;
    } else {
        SDL_Log("Error: Failed to open audio stream");
    }
}



void CAudio::RunL()
{
    iTimerActive = EFalse;

}

void CAudio::DoCancel()
{
    iTimerActive = EFalse;
    iTimer.Cancel();
}

void CAudio::StartThread()
{
    TInt heapMinSize = 8192;        // 8 KB initial heap size.
    TInt heapMaxSize = 1024 * 1024; // 1 MB maximum heap size.


    TInt err = iProcess.Create(_L("ProcessThread"), ProcessThreadCB, KDefaultStackSize * 2, &User::Heap(), this);
    if (err == KErrNone)
    {
        TThreadPriority prio = EPriorityNormal;

        const char *prioHint = SDL_GetHint(SDL_HINT_AUDIO_NGAGE_PROCESS_PRIORITY);
        if (prioHint) {
            // Symbian priorities: 10 (MuchLess), 20 (Less), 30 (Normal), 40 (More)
            prio = (TThreadPriority)SDL_atoi(prioHint);
            RThread().SetPriority(prio);
        }


        iProcess.SetPriority(prio);
        iProcess.Resume();
    } else {
        SDL_Log("Error: Failed to create audio processing thread: %d", err);
    }
}

void CAudio::StopThread()
{
    if (iStreamStarted) {
        iProcess.Kill(KErrNone);
        iProcess.Close();
        iStreamStarted = EFalse;
    }
}

/***************************************************
* ProcessThreadCB -
*
* This thread calls the SDL mixer when the buffer is ready and self->iState == EStatePlaying (basically other than initial stated, when not writing)
*
* It only mixes, never calls WriteL
****************************************************/

/* DG14: diagnostico sin cambiar reproduccion ni temporizacion. */
static volatile TInt dg14_fills = 0;
static volatile TInt dg14_write_attempts = 0;
static volatile TInt dg14_write_ok = 0;
static volatile TInt dg14_write_errors = 0;
static volatile TInt dg14_copy_ok = 0;
static volatile TInt dg14_copy_abort = 0;
static volatile TInt dg14_copy_errors = 0;
static volatile TInt dg14_underflows = 0;
static volatile TInt dg14_ticks = 0;
static volatile TInt dg14_ticks_writing = 0;
static volatile TInt dg14_ticks_ready = 0;
static volatile TInt dg14_last_state = -1;

extern "C" bool NGAGEAUDIO_MixNextBuffer(SDL_AudioDevice *device);
TInt CAudio::ProcessThreadCB(TAny *aPtr)
{
    DG06_AudioMark("DG06 PROCESS_THREAD_ENTER");
    CTrapCleanup *cleanup = CTrapCleanup::New();
    if (!cleanup)
        return KErrNoMemory;
  
    CAudio *self = static_cast<CAudio *>(aPtr);
    SDL_AudioDevice *device = NGAGE_GetAudioDeviceAddr();
    dg68_proc(1,(int)self->iState,(int)self->iBufferReady,0);


    TInt processTick = 5000; // DG12: 5ms en hilo mezclador
    const char *tickHint = SDL_GetHint(SDL_HINT_AUDIO_NGAGE_PROCESS_TICK);
    if (tickHint)
    {
        processTick = SDL_atoi(tickHint) * 1000;
    }

    while (self->iStreamStarted)
    {
        ++dg14_ticks;
        if ((dg14_ticks % 20)==0) dg68_proc(2,(int)self->iState,(int)self->iBufferReady,(int)dg14_ticks);
        dg14_last_state = (TInt)self->iState;
        if (self->iState == EStateWriting) ++dg14_ticks_writing;
        if (self->iState == EStatePlaying && self->iBufferReady)
            ++dg14_ticks_ready;
        if (self->iState == EStatePlaying && !self->iBufferReady)
        {
             /* Ask SDL to mix audio into buffer[fill_index]*/
            static TInt dg06_mix_once = 0;
if (!dg06_mix_once) DG06_AudioMark("DG06 FIRST_MIX_BEGIN");
/* DG17: reproducir PCM NES mediante SDL3. */
if (!device || !NGAGEAUDIO_MixNextBuffer(device)) { dg68_proc(4,(int)self->iState,(int)self->iBufferReady,-1); DG06_AudioMark("DG17 MIX_FAILED"); break; }
dg68_proc(3,(int)self->iState,(int)self->iBufferReady,(int)dg14_fills+1);
++dg14_fills;
if (dg14_fills == 1) DG06_AudioMark("DG17 MIX_FIRST");
if (dg14_fills == 100) { /* DG70: sin I/O en MIX_100 */ }
static TInt dg07_mix_count = 0;
++dg07_mix_count;
if (dg07_mix_count == 2) DG06_AudioMark("DG07 MIX_2");
if (dg07_mix_count == 10) DG06_AudioMark("DG07 MIX_10");
if (dg07_mix_count == 100) { /* DG70: sin I/O en MIX_100 */ }
if (!dg06_mix_once) {
    DG06_AudioMark("DG06 FIRST_MIX_DONE");
    dg06_mix_once = 1;
}

             /*  Signal AudioThreadCB to write it*/
            self->iBufferReady = ETrue;
        }
        else
        {
            /*if we are not ready to obtain the mix data we sleep a bit this thread*/
            User::After(processTick);
        }
    }

    delete cleanup;
    return KErrNone;
}

static TBool gAudioRunning;
/***************************************************
* AudioThreadCB -
*
* This thread owns the scheduler and calls WriteL, wich queues the assigned sound buffer to be played
****************************************************/

// DG12: llamar SOLO desde AudioThreadCB / callbacks del mismo scheduler.
// No se hace WriteL desde ProcessThreadCB: ese hilo unicamente mezcla SDL.
void CAudio::TryWriteNextBuffer()
{
    if (!gAudioRunning || !iStreamStarted || !iStream) return;
    if (iState != EStatePlaying || !iBufferReady) return;

    SDL_AudioDevice *device = NGAGE_GetAudioDeviceAddr();
    if (!device || !device->hidden || device->buffer_size <= 0) return;
    SDL_PrivateAudioData *phdata = (SDL_PrivateAudioData *)device->hidden;
    const TInt idx = phdata->fill_index;
    if (idx < 0 || idx > 1 || !phdata->buffer[idx]) return;

    // Descriptor siempre apunta a un bloque reservado por SDL, no a la pila.
    // Solo se vuelve a reutilizar cuando MaoscBufferCopied lo permite.
    iState = EStateWriting;
    iBufferReady = EFalse;
    iBufDes.Set(phdata->buffer[idx], device->buffer_size, device->buffer_size);
    dg68_aud(13,(int)iState,(int)iBufferReady,(int)device->buffer_size);

    static TInt dg12_write_count = 0;
    if (dg12_write_count == 0) DG06_AudioMark("DG12 FIRST_WRITE_BEGIN");
    TRAPD(werr, iStream->WriteL(iBufDes));
    ++dg14_write_attempts;
    dg68_aud(14,(int)iState,(int)iBufferReady,(int)werr);
    if (werr == KErrNone) ++dg14_write_ok;
    else ++dg14_write_errors;
    ++dg12_write_count;
    if (dg12_write_count == 1) DG06_AudioMark(werr == KErrNone ? "DG12 FIRST_WRITE_OK" : "DG12 FIRST_WRITE_ERROR");
    if (dg12_write_count == 10) DG06_AudioMark("DG12 WRITE_10");
    if (dg12_write_count == 100) { /* DG70: sin I/O en WRITE_100 */ }

    if (werr == KErrNone) {
        // El bloque actual queda inmovil hasta la proxima notificacion Copy.
        phdata->fill_index = 1 - idx;
    } else {
        // No se descarta silenciosamente el bloque en un fallo inmediato.
        iState = EStatePlaying;
        iBufferReady = ETrue;
        static TInt dg12_error_count = 0;
        if (dg12_error_count < 4) {
            char msg[64];
            SDL_snprintf(msg, sizeof(msg), "DG12 WRITEL_ERROR=%d", (int)werr);
            DG06_AudioMark(msg);
        }
        ++dg12_error_count;
    }
}
/* 2.5.1: only from the audio thread's timer, never from the stream's own notices */
static void PG_CloseStream(CAudio *audio)
{
    if (!audio->iStream) return;
    pg_closing = 1;
    audio->iState = EStateDone;   /* the mixing thread waits while it is not EStatePlaying */
    audio->iStream->Stop();
    delete audio->iStream;
    audio->iStream = NULL;
    audio->iState = EStateDone;
    pg_closing = 0;
}
static void PG_OpenStream(CAudio *audio)
{
    PG_CloseStream(audio);
    CMdaAudioOutputStream *st = NULL;
    TRAPD(err, st = CMdaAudioOutputStream::NewL(*audio));
    if (err != KErrNone || !st) {
        ++np_audErrs; np_audLast = err;
        pg_retry = PG_RETRY_TICKS;
        return;
    }
    audio->iStream = st;
    audio->Start();   /* then MaoscOpenComplete */
}
static void PG_StreamTick(CAudio *audio)
{
    static int done = 0;
    int seq = np_audSeq;
    if (seq != done) {
        done = seq;
        pg_retry = np_audWant ? 1 : 0;
        PG_CloseStream(audio);
    }
    if (pg_retry > 0 && --pg_retry == 0) PG_OpenStream(audio);
}
/* DG151: trabajo periodico del hilo de audio (antes era el cuerpo del bucle). */
static TInt dg151_AudioTick(TAny *aPtr)
{
    CAudio *audio = static_cast<CAudio *>(aPtr);
    static unsigned int dg68_loop_count = 0;
    if (!gAudioRunning) {
        CActiveScheduler::Stop();
        return 0;
    }
    PG_StreamTick(audio);
    if ((++dg68_loop_count % 20) == 0)
        dg68_aud(11, (int)audio->iState, (int)audio->iBufferReady, (int)dg68_loop_count);
    if (audio->iBufferReady) {
        audio->TryWriteNextBuffer();
    }
    return 1;
}

TInt AudioThreadCB(TAny *aParams)
{
    DG06_AudioMark("DG06 AUDIO_THREAD_ENTER");
    CTrapCleanup *cleanup = CTrapCleanup::New();
    CActiveScheduler *scheduler = new CActiveScheduler();
    CActiveScheduler::Install(scheduler);
    
    TRAPD(err, {
        TInt latency = *(TInt *)aParams;
        CAudio *audio = CAudio::NewL(latency);
        CleanupStack::PushL(audio);

        audio->iBufferReady = EFalse;

        gAudioRunning = ETrue;
        dg68_aud(10,(int)audio->iState,(int)audio->iBufferReady,0);
        audio->Start();
      

        TInt processTick = 5000; // Default 5ms
        const char *tickHint = SDL_GetHint(SDL_HINT_AUDIO_NGAGE_PROCESS_TICK);
        if (tickHint) {
            processTick = SDL_atoi(tickHint) * 1000;
        }


        /* DG151: el hilo de audio usa el planificador de Symbian de la forma normal
           (CActiveScheduler::Start + temporizador periodico). Antes hacia RunIfReady +
           User::After: los avisos de "bloque copiado" del telefono nunca se descontaban del
           semaforo del hilo, se acumulaban, y cada espera tardaba mas y mas (el emulador
           se iba frenando con el tiempo y se recuperaba al cerrar). */
        CPeriodic *dg151_tick = CPeriodic::NewL(CActive::EPriorityLow);
        CleanupStack::PushL(dg151_tick);
        dg151_tick->Start(processTick, processTick, TCallBack(dg151_AudioTick, audio));
        CActiveScheduler::Start();
        dg151_tick->Cancel();
        CleanupStack::PopAndDestroy(dg151_tick);

        CleanupStack::PopAndDestroy(audio);
    });

    delete scheduler;
    delete cleanup;
    return err;
}

/***************************************************
* MaoscOpenComplete -
*
* Opens the audiostream
*
* *******************************************************/

void CAudio::MaoscOpenComplete(TInt aError)
{
    dg68_aud(12,(int)iState,(int)iBufferReady,(int)aError);
    DG06_AudioMark(aError == KErrNone ? "DG06 NATIVE_OPEN_OK" : "DG06 NATIVE_OPEN_ERROR");
    if (aError != KErrNone && np_audOpens > 0)
    {
        /* 2.5.1: opening it again failed (the phone is using the sound): the
           same rate later, never a lower one */
        ++np_audErrs; np_audLast = aError;
        iState = EStateDone;
        pg_retry = PG_RETRY_TICKS;
        return;
    }
    if (aError != KErrNone && np_audRate != 8000)
    {
        /* GB06: this rate is refused: try again at 8000 Hz */
        np_audErr = aError;
        np_audRate = 8000;
        iStreamSettings.iSampleRate = TMdaAudioDataSettings::ESampleRate8000Hz;
        iStream->Open(&iStreamSettings);
        return;
    }
    if (aError == KErrNone && iStreamStarted)
    {
        /* 2.5.1: opened again: the mixing thread is already there */
        iStream->SetVolume(iStream->MaxVolume());
        ++np_audOpens;
        iState = EStatePlaying;
        np_audOpen = 1;
        return;
    }
    np_audOpen = aError == KErrNone ? 1 : -1;
    if (aError == KErrNone)
    {
        ++np_audOpens;
        /*setting the volume to max, users can change the volume later of their channels individually in code*/
        iStream->SetVolume(iStream->MaxVolume());

        /* Wait until SDL has set devptr and hidden data.
           1.6.1: stop waiting when the app is closing. If no game was loaded
           (no ROMs, or exit from the list), SDL's audio device is never
           opened: this loop never ended, the audio thread never stopped,
           DeinitAudio waited for it forever and the app could not be closed,
           not even from the task manager. */
        SDL_AudioDevice *device = NULL;
        while (!device || !device->hidden) {
            if (!*(volatile TBool *)&gAudioRunning) return;
            User::After(10000); // 10ms poll
            device = NGAGE_GetAudioDeviceAddr();
        }

        /* Now start the ProcessThreadCB thread (iStreamStarted only once it
           exists, so ~CAudio never kills a thread that was not created) */
        iStreamStarted = ETrue;
        StartThread();
        dg68_aud(18,(int)iState,(int)iBufferReady,0);

        /* Kickstart: device is guaranteed valid now*/
        this->iState = EStatePlaying;
       

    }
    else
    {
        SDL_Log("Error: Failed to open audio stream: %d", aError);
    }
}

/***************************************************
 * MaoscOpenComplete -
 *
 * This signals the mixed data has been finally copied to the designated audio buffer
 *
 * *******************************************************/

void CAudio::MaoscBufferCopied(TInt aError, const TDesC8 & /*aBuffer*/)
{
    if (pg_closing) return;   /* 2.5.1 */
    dg68_aud(15,(int)iState,(int)iBufferReady,(int)aError);
    if (aError == KErrNone) ++dg14_copy_ok;
    else if (aError == KErrAbort) ++dg14_copy_abort;
    else ++dg14_copy_errors;
    static TInt dg07_copied = 0;
    ++dg07_copied;
    if (dg07_copied == 1) DG06_AudioMark("DG07 BUFFER_COPIED_1");
    if (dg07_copied == 2) DG06_AudioMark("DG07 BUFFER_COPIED_2");
    if (dg07_copied == 10) DG06_AudioMark("DG07 BUFFER_COPIED_10");
    if (dg07_copied == 100) { /* DG70: sin I/O en COPY_100 */ }
    if (aError != KErrNone) DG06_AudioMark("DG07 BUFFER_COPIED_ERROR");
if (aError != KErrNone) {
    static TInt dg08_copy_errors = 0;
    if (dg08_copy_errors < 6) {
        char dg08_msg[96];
        SDL_snprintf(dg08_msg, sizeof(dg08_msg),
                     "DG08 COPY_ERROR_CODE=%d STATE=%d",
                     (int)aError, (int)iState);
        DG06_AudioMark(dg08_msg);
    }
    ++dg08_copy_errors;
}
    if (aError == KErrNone)
    {
        iState = EStatePlaying;
        TryWriteNextBuffer(); // DG12
    }
    else if (aError == KErrAbort)
    {
        /* The stream has been stopped.*/
        iState = EStateDone;
        ++np_audErrs; np_audLast = aError;
        pg_retry = PG_RETRY_TICKS;   /* 2.5.1: not by us: open it again */
    }
    else if (aError != KErrUnderflow)   /* (an underflow: MaoscPlayComplete goes on) */
    {
        ++np_audErrs; np_audLast = aError;
        pg_retry = PG_RETRY_TICKS;
        SDL_Log("Error: Failed to copy audio buffer: %d", aError);
    }
}

/***************************************************
 * MaoscPlayComplete -
 *
 * The result after playing the mixed chunk
 *
 * *******************************************************/

void CAudio::MaoscPlayComplete(TInt aError)
{
    if (pg_closing) return;   /* 2.5.1 */
    dg68_aud(16,(int)iState,(int)iBufferReady,(int)aError);
    if (aError == KErrUnderflow) ++dg14_underflows;
    static TInt dg07_complete = 0;
    ++dg07_complete;
    if (dg07_complete == 1) { /* DG69: sin log en callback */ }
if (dg07_complete <= 6) {
    char dg08_msg[96];
    SDL_snprintf(dg08_msg, sizeof(dg08_msg),
                 "DG08 PLAY_ERROR_CODE=%d UNDERFLOW_CODE=%d STATE=%d",
                 (int)aError, (int)KErrUnderflow, (int)iState);
    /* DG69: sin log aqui; DG68 evento 16 captura aError */
}
    /* DG69: sin log en callback */
   
    /* If we finish due to an underflow, we'll need to restart playback.
     Normally KErrUnderlow is raised   at stream end, but in our case the API
     should never see the stream end -- we are continuously feeding it more
     data!  Many underflow errors mean that the latency target is too low.*/
    if (aError == KErrUnderflow)
    {
        /* DG09: recover without stopping the native stream. */
        dg68_aud(17,(int)iState,(int)iBufferReady,(int)aError);
        /* DG69: sin log en callback */
        ++np_audUnder;
        pg_retry = 0;
        iState = EStatePlaying;
        TryWriteNextBuffer(); // DG12
        dg68_aud(19,(int)iState,(int)iBufferReady,(int)aError); /* DG69: RECOVERY_DONE */
return;
    }
    /* 2.5.1: the phone took the sound away (it stayed silent before): try again */
    ++np_audErrs; np_audLast = aError;
    iState = EStateDone;
    pg_retry = PG_RETRY_TICKS;

    /* We shouldn't get here.*/
    SDL_Log("%s: %d", SDL_FUNCTION, aError);
}



TBool AudioIsReady()
{
    return gAudioRunning;
}



RThread audioThread;

void InitAudio(TInt *aLatency)
{
    // Check if the user has provided a custom latency value via a hint
    const char *hint = SDL_GetHint(SDL_HINT_AUDIO_NGAGE_LATENCY);
    if (hint) {
        *aLatency = (TInt)SDL_atoi(hint);
    }

    _LIT(KAudioThreadName, "AudioThread");

    TInt err = audioThread.Create(KAudioThreadName, AudioThreadCB, KDefaultStackSize, &User::Heap(), aLatency);
    if (err != KErrNone) {
        User::Leave(err);
    }

    audioThread.Resume();
}

void DeinitAudio()
{
    gAudioRunning = EFalse;

    TRequestStatus status;
    audioThread.Logon(status);
    User::WaitForRequest(status);

    {
        char dg14_msg[192];
        SDL_snprintf(dg14_msg, sizeof(dg14_msg),
            "DG14 TOTAL pcm=%d wtry=%d wok=%d werr=%d copy=%d abort=%d cerr=%d under=%d",
            (int)dg14_fills, (int)dg14_write_attempts,
            (int)dg14_write_ok, (int)dg14_write_errors,
            (int)dg14_copy_ok, (int)dg14_copy_abort,
            (int)dg14_copy_errors, (int)dg14_underflows);
        DG06_AudioMark(dg14_msg);

        SDL_snprintf(dg14_msg, sizeof(dg14_msg),
            "DG14 STATE last=%d ticks=%d writing=%d ready=%d",
            (int)dg14_last_state, (int)dg14_ticks,
            (int)dg14_ticks_writing, (int)dg14_ticks_ready);
        DG06_AudioMark(dg14_msg);
    }
    audioThread.Close();
}

#endif // SDL_AUDIO_DRIVER_NGAGE
