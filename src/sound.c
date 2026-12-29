/*---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------
 */

/* sound.cpp: implementation of the sound class. */

#include "types.h"

#ifdef DRZ80
#include "DrZ80_support.h"
#else
#if defined(CZ80)
#include "cz80_support.h"
#else
#include "z80.h"
#endif
#endif

#include <math.h>

#define Machine (&m_emuInfo)

#include "neopopsound.h"
#include "neopop_blip.h"

int sndCycles = 0;

int neopop_audio_accurate = 0; /* 0 = fast per-sample, 1 = band-limited Blip */

/* Re-derive the Blip synth parameters from the live chip register state, then
 * advance the band-limited synth by 'cycles' chip cycles. Keeping the Blip path
 * a pure observer of toneChip/noiseChip avoids duplicating the register decode. */
static void neopop_blip_sync_from_chips(void)
{
   int c;

   for (c = 0; c < 3; c++)
      neopop_blip_sync_tone(c,
            neopop_sound_tone_divider(c),
            neopop_sound_tone_volume(c));

   neopop_blip_sync_noise(
         neopop_sound_noise_divider(),
         neopop_sound_noise_volume(),
         neopop_sound_noise_feedback_periodic());
}

void soundStep(int cycles)
{
   sndCycles+= cycles;
   np_dacT+= cycles;   /* NP41 */

   if (neopop_audio_accurate)
   {
      neopop_blip_sync_from_chips();
      neopop_blip_run(cycles);
   }
}

/*
 *
 * Neogeo Pocket Sound system
 *
 */

unsigned int	ngpRunning;

void ngpSoundStart(void)
{
   ngpRunning = 1;	/* ? */
#if defined(DRZ80) || defined(CZ80)
   Z80_Reset();
#else
   z80Init();
   z80SetRunning(1);
#endif
}

/* Execute all gained cycles (divided by 2) */
/* NP13: the Z80 of the NGPC runs at half the TLCS-900H clock (3.072 MHz).
 * RACE gave it half of the pending time but only took that half off the
 * count, so in the long run it ran at the full 6.144 MHz: twice the real
 * speed and twice the work. Now the whole pending time is used up. The old
 * behaviour stays available (pencil + 7, Z80.TXT) to compare the sound. */
int np_z80Double = 0;
void ngpSoundOff(void);
void ngpSoundExecute(void)
{
#if defined(DRZ80) || defined(CZ80)
   int toRun = sndCycles/2;
   if(ngpRunning)
   {
      extern volatile unsigned char np_sec;   /* NP05: sampling profiler */
      unsigned char prev = np_sec;
      np_sec = 2;
      Z80_Execute(toRun);
      np_sec = prev;
   }
   if (np_z80Double)
      sndCycles -= toRun;
   else
      sndCycles -= toRun * 2;
#else
   int		elapsed;
   while(sndCycles > 0)
   {
      elapsed = z80Step();
      sndCycles-= (2*elapsed);
   }
#endif
}

/* NP41: the two control registers are separate things: 0xB8 is the tone chip
 * (0x55 on, 0xAA off: the voice channel is used) and 0xB9 the Z80 (0x55 runs,
 * 0xAA held in reset). RACE stopped and restarted the Z80 with both, so a
 * voice also restarted the music program. */
extern unsigned char *cpuram;
void ngpSoundControl(unsigned int addr, unsigned char data)
{
   if (cpuram[addr] != data) np_sndTrace(addr, data);   /* NP42 */
   if (addr == 0xB8)
   {
      if (data == 0xAA) { ngpSoundExecute(); np_psgReset(); }
   }
   else if (data == 0x55) { if (!ngpRunning) ngpSoundStart(); }
   else if (data == 0xAA) { ngpSoundExecute(); ngpSoundOff(); }
}

/* Switch sound system off */
void ngpSoundOff(void)
{
   ngpRunning = 0;
#if defined(DRZ80) || defined(CZ80)

#else
   z80SetRunning(0);
#endif
}

/* Generate interrupt to ngp sound system */
void ngpSoundInterrupt(void)
{
   if (ngpRunning)
   {
#if defined(DRZ80) || defined(CZ80)
      Z80_Cause_Interrupt(0x100); /* Z80_IRQ_INT??? */
#else
      z80Interrupt(0);
#endif
   }
}
