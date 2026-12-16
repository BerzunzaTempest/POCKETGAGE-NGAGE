/* NP01: Symbian helpers for the Neo Geo Pocket emulator (N-Gage QD), taken
 * from the Metal Gear Solid Mobile port (MG03..MG36).
 *  - RAM totals from the kernel
 *  - largest RChunk that can be committed (alone, and next to a 1.2 MB one)
 *  - running ARM and Thumb code written into a chunk at run time
 */
#include <e32std.h>
#include <e32base.h>
#include <e32hal.h>
#include <e32svr.h>
#include <f32file.h>
#include <bitdev.h>
#include <w32std.h>

extern "C" void MG_RamInfo(int *total, int *freeb, int *maxfree)
{
    TMemoryInfoV1Buf buf;
    UserHal::MemoryInfo(buf);
    *total = buf().iTotalRamInBytes;
    *freeb = buf().iFreeRamInBytes;
    *maxfree = buf().iMaxFreeRamInBytes;
}

extern "C" void MG_MakeDir(void)
{
    RFs fs;
    if (fs.Connect() == KErrNone) {
        fs.MkDirAll(_L("E:\\NGPC\\"));
        fs.Close();
    }
}

extern "C" void MG_MakeDataDir(void)
{
    RFs fs;
    if (fs.Connect() == KErrNone) {
        fs.MkDirAll(_L("E:\\MGS\\data\\"));
        fs.Close();
    }
}

/* MG12: estlib has no remove(): delete a file with the file server.
 * 0 = deleted, otherwise the Symbian error code. */
/* MG14: read-only card files through RFile, reading at an absolute position
 * (no seek, no C library FILE in between) */
static RFs mg_rfs;
static int mg_rfsOpen = 0;
extern "C" void *MG_RFOpen(const char *path, unsigned *size)
{
    TBuf16<256> name;
    TInt i, sz = 0;
    RFile *f;
    if (!mg_rfsOpen) {
        if (mg_rfs.Connect() != KErrNone) return 0;
        mg_rfsOpen = 1;
    }
    for (i = 0; path[i] && i < 255; i++)
        name.Append((TUint16)(unsigned char)path[i]);
    f = new RFile;
    if (!f) return 0;
    if (f->Open(mg_rfs, name, EFileRead | EFileShareReadersOnly) != KErrNone) {
        delete f;
        return 0;
    }
    f->Size(sz);
    *size = (unsigned)sz;
    return f;
}
extern "C" int MG_RFRead(void *h, unsigned pos, void *buf, unsigned len)
{
    TPtr8 p((TUint8 *)buf, 0, (TInt)len);
    if (((RFile *)h)->Read((TInt)pos, p, (TInt)len) != KErrNone) return 0;
    return p.Length();
}
extern "C" void MG_RFClose(void *h)
{
    ((RFile *)h)->Close();
    delete (RFile *)h;
}

extern "C" int MG_DeleteFile(const char *path)
{
    RFs fs;
    TBuf16<256> name;
    TInt i, r;
    for (i = 0; path[i] && i < 255; i++)
        name.Append((TUint16)(unsigned char)path[i]);
    r = fs.Connect();
    if (r != KErrNone)
        return r;
    r = fs.Delete(name);
    fs.Close();
    return r;
}

extern "C" void MG_Heap(int *cells, int *total, int *avail, int *biggest)
{
    TInt tot = 0, big = 0;
    *cells = User::AllocSize(tot);
    *total = tot;
    *avail = User::Available(big);
    *biggest = big;
}

/* Tries to commit a local chunk of 'size' bytes and writes one byte per 4 KB
 * page. 0 = it worked, otherwise the Symbian error code. */
extern "C" int MG_ChunkTry(int size)
{
    RChunk c;
    TInt e = c.CreateLocal(size, size);
    if (e != KErrNone) return e;
    volatile TUint8 *p = c.Base();
    for (TInt i = 0; i < size; i += 4096) p[i] = (TUint8)i;
    c.Close();
    return 0;
}

/* Chunks kept open between calls (slot 0 and 1). */
static RChunk mg_keep[2];
static int mg_keepOpen[2] = {0, 0};

extern "C" void *MG_ChunkKeep(int slot, int size)
{
    if (slot < 0 || slot > 1) return 0;
    if (mg_keepOpen[slot]) { mg_keep[slot].Close(); mg_keepOpen[slot] = 0; }
    if (mg_keep[slot].CreateLocal(size, size) != KErrNone) return 0;
    mg_keepOpen[slot] = 1;
    return mg_keep[slot].Base();
}

extern "C" void MG_ChunkFree(int slot)
{
    if (slot < 0 || slot > 1) return;
    if (mg_keepOpen[slot]) { mg_keep[slot].Close(); mg_keepOpen[slot] = 0; }
}

/* gives the free cells at the top of the program heap back to the system */
extern "C" int MG_HeapCompress(void)
{
    return User::Heap().Compress();
}

extern "C" int MG_AllocLen(void *p)
{
    return p ? User::AllocLen(p) : 0;
}

/* direct access to the LCD memory (taken from GPFCE / Keen): 32-byte header +
 * 176x208 XRGB4444, one line = 176 pixels */
extern "C" unsigned short *MG_ScreenBase(void)
{
    static unsigned short *base = 0;
    static int tried = 0;
    if (!tried) {
        tried = 1;
        TPckgBuf<TScreenInfoV01> infoBuf;
        UserSvr::ScreenInfo(infoBuf);
        TScreenInfoV01 &si = infoBuf();
        if (si.iScreenAddressValid && si.iScreenAddress &&
            si.iScreenSize.iWidth == 176 && si.iScreenSize.iHeight == 208)
            base = (unsigned short *)si.iScreenAddress + 16;
    }
    return base;
}

static CFbsScreenDevice *mg_dev = 0;
static int mg_devTried = 0;
extern "C" int MG_ScreenUpdate(void)
{
    if (!mg_devTried) {
        mg_devTried = 1;
        TRAPD(err, mg_dev = CFbsScreenDevice::NewL(_L("scdv"), EColor4K));
        if (err != KErrNone) mg_dev = 0;
    }
    if (!mg_dev) return 0;
    TRegionFix<1> full(TRect(0, 0, 176, 208));
    mg_dev->Update(full);
    return 1;
}

extern "C" void MG_KeepAwake(void)
{
    User::ResetInactivityTime();
}

/* MG04: crash report. The kernel calls this on the faulting thread when the
 * game's code hits an access violation or an invalid instruction; it hands the
 * exception type to the C side, which logs it, looks for game addresses on
 * the stack and leaves the game. */
extern "C" void NP_OnException(int type, unsigned *stackHere);
static void MG_ExcHandler(TExcType aType)
{
    unsigned here = 0;
    NP_OnException((int)aType, &here);
}
extern "C" int MG_InstallExceptionHandler(void)
{
    RThread me;
    return me.SetExceptionHandler(MG_ExcHandler, KExceptionFault | KExceptionInteger);
}
extern "C" void MG_RemoveExceptionHandler(void)
{
    RThread me;
    me.SetExceptionHandler(NULL, 0);
}


/* MG17: pencil (edit) key and the '*' key, as in GPFCE and Keen 4. SDL gives
 * no pencil, and turns '*' into '8'; an own invisible window group without
 * focus captures their scan codes. */
static RWsSession *mg_pws = 0;
static RWindowGroup *mg_pwg = 0;
static TRequestStatus mg_pst;
static int mg_pen_ok = 0, mg_pen = 0, mg_star = 0, mg_pcapon = 0;
static TInt mg_pcap[3] = { -1, -1, -1 };
static void mg_pcap_on(void)
{
    if (mg_pcapon || !mg_pwg) return;
    mg_pcap[0] = mg_pwg->CaptureKeyUpAndDowns(EStdKeyLeftShift, 0, 0);
    mg_pcap[1] = mg_pwg->CaptureKeyUpAndDowns(EStdKeyRightShift, 0, 0);
    mg_pcap[2] = mg_pwg->CaptureKeyUpAndDowns('*', 0, 0);
    mg_pcapon = 1;
}
static void mg_pcap_off(void)
{
    int i;
    if (!mg_pcapon || !mg_pwg) return;
    for (i = 0; i < 3; i++) {
        if (mg_pcap[i] >= 0) mg_pwg->CancelCaptureKeyUpAndDowns(mg_pcap[i]);
        mg_pcap[i] = -1;
    }
    mg_pcapon = 0;
    mg_pen = mg_star = 0;
}
extern "C" void MG_PenCapture(int on)
{
    if (!mg_pen_ok) return;
    if (on) mg_pcap_on(); else mg_pcap_off();
}
extern "C" int MG_PenInit(void)
{
    if (mg_pen_ok) return 1;
    mg_pws = new RWsSession;
    if (!mg_pws) return -1;
    if (mg_pws->Connect() != KErrNone) { delete mg_pws; mg_pws = 0; return -2; }
    mg_pwg = new RWindowGroup(*mg_pws);
    if (!mg_pwg) return -3;
    if (mg_pwg->Construct((TUint32)mg_pwg, EFalse) != KErrNone) { delete mg_pwg; mg_pwg = 0; return -4; }
    mg_pwg->EnableReceiptOfFocus(EFalse);
    mg_pcap_on();
    if (mg_pcap[0] < 0 && mg_pcap[1] < 0) return -5;
    mg_pst = KRequestPending;
    mg_pws->EventReady(&mg_pst);
    mg_pen_ok = 1;
    return 1;
}
/* bit 0: pencil held, bit 1: '*' held (polled, never blocks) */
extern "C" int MG_PenPoll(void)
{
    if (!mg_pen_ok) return 0;
    while (mg_pst != KRequestPending) {
        TWsEvent e;
        mg_pws->GetEvent(e);
        if (e.Type() == EEventKeyDown || e.Type() == EEventKeyUp) {
            int down = e.Type() == EEventKeyDown;
            if (e.Key()->iScanCode == '*') mg_star = down;
            else mg_pen = down;
        }
        mg_pst = KRequestPending;
        mg_pws->EventReady(&mg_pst);
    }
    return mg_pen | (mg_star << 1);
}

/* MG33: is the game the app in front? It writes straight into the screen
   memory, so when the user opens the phone menu (Menu key), another app, a
   call or a notice, it must stop drawing or it covers the phone (as GPFCE
   DG173). In front = the window group with the focus belongs to this
   process. On any error the answer is "in front", so the game never stays
   stopped by mistake. */
static RWsSession *mg_fws = 0;
static int mg_fws_tried = 0, mg_fg_last = 1, mg_fg_info = 0;
extern "C" int MG_Foreground(void)
{
    TInt id;
    TThreadId tid;
    if (!mg_fws_tried) {
        mg_fws_tried = 1;
        mg_fws = new RWsSession;
        if (mg_fws && mg_fws->Connect() != KErrNone) { delete mg_fws; mg_fws = 0; }
    }
    if (!mg_fws) { mg_fg_info = 1; return 1; }
    id = mg_fws->GetFocusWindowGroup();
    if (id <= 0) { mg_fg_info = 2; return mg_fg_last; }
    if (mg_fws->GetWindowGroupClientThreadId(id, tid) != KErrNone) { mg_fg_info = 3; return 1; }
    if (tid == RThread().Id()) { mg_fg_info = 4; mg_fg_last = 1; return 1; }
    {
        RThread th;
        RProcess pr;
        TInt r;
        int mine;
        if (th.Open(tid) != KErrNone) { mg_fg_info = 5; mg_fg_last = 0; return 0; }
        r = th.Process(pr);
        th.Close();
        if (r != KErrNone) { mg_fg_info = 6; mg_fg_last = 0; return 0; }
        mine = (pr.Id() == RProcess().Id()) ? 1 : 0;
        pr.Close();
        mg_fg_info = mine ? 7 : 8;
        mg_fg_last = mine;
        return mine;
    }
}
extern "C" int MG_ForegroundInfo(void) { return mg_fg_info; }

/* MG17: makes every folder of a file path ("E:\\a\\b\\file" -> a, a\\b) */
extern "C" int MG_MakeDirsFor(const char *path)
{
    RFs fs;
    TBuf16<256> name;
    TInt i, last = -1, r;
    for (i = 0; path[i] && i < 255; i++) {
        name.Append((TUint16)(unsigned char)path[i]);
        if (path[i] == '\\') last = i;
    }
    if (last < 0) return 0;
    name.SetLength(last + 1);
    if (fs.Connect() != KErrNone) return -1;
    r = fs.MkDirAll(name);
    fs.Close();
    return (r == KErrNone || r == KErrAlreadyExists) ? 0 : r;
}

/* NP01: first ROM in a folder, by name order: *.ngc, *.ngp, *.npc.
 * out gets the full path. Returns 1 if one was found. */
extern "C" int MG_FindRom(const char *dir, char *out, int outLen)
{
    RFs fs;
    CDir *list = 0;
    TBuf<160> wdir;
    int found = 0, i, n;
    if (fs.Connect() != KErrNone) return 0;
    for (n = 0; dir[n] && n < 150; n++) wdir.Append((TChar)(TUint8)dir[n]);
    wdir.Append(_L("*"));
    if (fs.GetDir(wdir, KEntryAttNormal, ESortByName, list) == KErrNone && list) {
        for (i = 0; i < list->Count() && !found; i++) {
            const TDesC &nm = (*list)[i].iName;
            TBuf<8> ext;
            TInt dot = nm.LocateReverse('.');
            if (dot < 0 || nm.Length() - dot > 5) continue;
            ext.Copy(nm.Mid(dot));
            ext.LowerCase();
            if (ext == _L(".ngc") || ext == _L(".ngp") || ext == _L(".npc")) {
                int k = 0, j;
                for (j = 0; dir[j] && k < outLen - 1; j++) out[k++] = dir[j];
                for (j = 0; j < nm.Length() && k < outLen - 1; j++) out[k++] = (char)nm[j];
                out[k] = 0;
                found = 1;
            }
        }
        delete list;
    }
    fs.Close();
    return found;
}

/* NP16: every ROM in the folder, sorted by name, for the game list.
 * names: max entries of len bytes each (file name only, no folder). */
extern "C" int MG_ListRoms(const char *dir, char *names, int max, int len)
{
    RFs fs;
    CDir *list = 0;
    TBuf<160> wdir;
    int count = 0, i, n;
    if (fs.Connect() != KErrNone) return 0;
    for (n = 0; dir[n] && n < 150; n++) wdir.Append((TChar)(TUint8)dir[n]);
    wdir.Append(_L("*"));
    if (fs.GetDir(wdir, KEntryAttNormal, ESortByName, list) == KErrNone && list) {
        for (i = 0; i < list->Count() && count < max; i++) {
            const TDesC &nm = (*list)[i].iName;
            TBuf<8> ext;
            TInt dot = nm.LocateReverse('.');
            if (dot < 0 || nm.Length() - dot > 5) continue;
            ext.Copy(nm.Mid(dot));
            ext.LowerCase();
            if (ext == _L(".ngc") || ext == _L(".ngp") || ext == _L(".npc")) {
                char *o = names + count * len;
                int j, k = 0;
                for (j = 0; j < nm.Length() && k < len - 1; j++) o[k++] = (char)nm[j];
                o[k] = 0;
                count++;
            }
        }
        delete list;
    }
    fs.Close();
    return count;
}

/* NP06: sampling profiler on a native Symbian thread (SDL could not create
 * one on the N-Gage, NP05). It sleeps one system tick at a time and counts
 * which part of the emulator was running (the byte *sec, set by the code). */
/* NP07: while the TLCS-900H is running it also notes the emulated program
 * counter, so the log can show where the game spends its time */
struct MgProf { volatile unsigned char *sec; volatile unsigned *counts; volatile int *stop;
                volatile unsigned *pc; volatile unsigned *pcBuf; volatile unsigned *pcIdx;
                volatile unsigned *zpc; volatile unsigned *zBuf; volatile unsigned *zIdx; };
static MgProf mg_prof;
static TInt MgProfThread(TAny *p)
{
    MgProf *pr = (MgProf *)p;
    while (!*pr->stop) {
        unsigned s;
        User::After(1000);
        s = *pr->sec & 15;
        pr->counts[s]++;
        if (s == 1 && pr->pc) {
            unsigned i = *pr->pcIdx;
            pr->pcBuf[i & 1023] = *pr->pc;
            *pr->pcIdx = i + 1;
        }
        if (s == 2 && pr->zpc) {          /* NP12: Z80 program counter too */
            unsigned i = *pr->zIdx;
            pr->zBuf[i & 1023] = *pr->zpc;
            *pr->zIdx = i + 1;
        }
    }
    return 0;
}
extern "C" int MG_ProfStart(volatile unsigned char *sec, volatile unsigned *counts, volatile int *stop,
                            volatile unsigned *pc, volatile unsigned *pcBuf, volatile unsigned *pcIdx,
                            volatile unsigned *zpc, volatile unsigned *zBuf, volatile unsigned *zIdx)
{
    RThread th;
    TInt r;
    mg_prof.sec = sec; mg_prof.counts = counts; mg_prof.stop = stop;
    mg_prof.pc = pc; mg_prof.pcBuf = pcBuf; mg_prof.pcIdx = pcIdx;
    mg_prof.zpc = zpc; mg_prof.zBuf = zBuf; mg_prof.zIdx = zIdx;
    r = th.Create(_L("np_prof"), MgProfThread, 4096, 4096, 16384, &mg_prof, EOwnerProcess);
    if (r != KErrNone) return r;
    th.SetPriority(EPriorityMuchMore);
    th.Resume();
    th.Close();
    return 0;
}

/* NP24: main stack size from our own .exe header (EPOC image, bytes 64-67) */
extern "C" int MG_ExeStackSize(void)
{
    RFs fs;
    RFile f;
    TBuf8<72> b;
    int r = -1;
    TFileName name = RProcess().FileName();
    if (fs.Connect() != KErrNone) return -2;
    if (f.Open(fs, name, EFileRead | EFileShareReadersOnly) == KErrNone) {
        if (f.Read(b, 72) == KErrNone && b.Length() >= 72 && b[16] == 'E' && b[17] == 'P' && b[18] == 'O' && b[19] == 'C')
            r = b[64] | (b[65] << 8) | (b[66] << 16) | (b[67] << 24);
        else r = -3;
        f.Close();
    } else r = -4;
    fs.Close();
    return r;
}

/* NP31: files of one extension (e.g. ".bmp" for the skins), sorted by name */
extern "C" int MG_ListExt(const char *dir, const char *ext, char *names, int max, int len)
{
    RFs fs;
    CDir *list = 0;
    TBuf<160> wdir;
    TBuf<8> want;
    int count = 0, i, n;
    for (n = 0; ext[n] && n < 7; n++) want.Append((TChar)(TUint8)ext[n]);
    want.LowerCase();
    if (fs.Connect() != KErrNone) return 0;
    for (n = 0; dir[n] && n < 150; n++) wdir.Append((TChar)(TUint8)dir[n]);
    wdir.Append(_L("*"));
    if (fs.GetDir(wdir, KEntryAttNormal, ESortByName, list) == KErrNone && list) {
        for (i = 0; i < list->Count() && count < max; i++) {
            const TDesC &nm = (*list)[i].iName;
            TBuf<8> e;
            TInt dot = nm.LocateReverse('.');
            if (dot < 0 || nm.Length() - dot > 7 || nm.Length() >= len) continue;
            e.Copy(nm.Mid(dot));
            e.LowerCase();
            if (e == want) {
                char *o = names + count * len;
                int j;
                for (j = 0; j < nm.Length(); j++) o[j] = (char)nm[j];
                o[j] = 0;
                count++;
            }
        }
        delete list;
    }
    fs.Close();
    return count;
}
