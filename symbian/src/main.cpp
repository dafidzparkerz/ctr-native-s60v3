/* Crash Team Racing on S60 3rd Edition: launcher (play, picture, keys), screen, sound, and the thread the game runs in.
   The game's thread has a lower priority than the user interface: when a picture is ready the interface copies it to the screen at once, and the game waits for that. */
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <aknutils.h>
#include <coecntrl.h>
#include <coemain.h>
#include <fbs.h>
#include <bitstd.h>
#include <bitdev.h>
#include <w32std.h>
#include <e32keys.h>
#include <e32std.h>
#include <hal.h>
#include <f32file.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>
#ifndef E6                                                   /* E6: the build for the Nokia E6 (Symbian^3, 640 x 480, touch, no soft keys) */
#include <cdsb.h>
#include <graphicsaccelerator.h>
#else
/* no way into the display's memory there: a stand-in that is never made (gCfg.iDirect stays 3) */
class CDirectScreenBitmap : public CBase { public: enum { EDoubleBuffer = 1 }; static CDirectScreenBitmap *NewL() { User::Leave(KErrNotSupported); return 0; } TInt Create(const TRect &, TInt) { return KErrNotSupported; } TInt BeginUpdate(TAcceleratedBitmapInfo &) { return KErrNotSupported; } void EndUpdate(TRequestStatus &) {} };
#endif
#include <remconinterfaceselector.h>
#include <remconcoreapitarget.h>
#include <remconcoreapitargetobserver.h>
#include "plat_api.h"
#include "sys_api.h"
extern "C" { int c_sprintf(char *o, const char *f, ...); int game_level(void); }
#define rt_fmt c_sprintf
typedef unsigned u32; typedef unsigned short u16;
#ifdef E6
#define VERSION "1.0 E6"
#else
#define VERSION "1.0"
#endif

const TUid KUidCtr = { 0xE0A7B00C };
static volatile TInt gKeys, gPause, gQuit, gDone, gHud, gFps, gMs, gUs[6], gVol = 80, gVolErr = 1, gVolCmds, gBeat, gStage, gUiStage, gSndDone; static RThread gGame, gSnd; static TInt gSndOn;
static char gMsg[260]; static TRequestStatus *volatile gWait; static TThreadId gUiId, gSndId; static RSemaphore gShown; static RFastLock gLock; static RMutex gFileLock;
static struct { const u16 *px; TInt w, h, st; } gPic;

/* ================================================================ keys ================================================================ */
enum { KKeys = 16, KKeys1 = 14, KMagic1 = 0x31525443, KMagic = 0x32525443 };          /* ..1: configuration file up to 0.3 */
struct SAction { const char *iName; TInt iBit, iKey, iAlt, iAlt2; };                                 /* iAlt: a second and third key, valid until the user changes the action */
static const SAction KAct[KKeys] = {
    { "Steer left", PAD_LEFT, EStdKeyLeftArrow, 0, 0 }, { "Steer right", PAD_RIGHT, EStdKeyRightArrow, 0, 0 }, { "Up", PAD_UP, EStdKeyUpArrow, 0, 0 }, { "Down", PAD_DOWN, EStdKeyDownArrow, 0, 0 },
    { "Gas / OK (X)", PAD_X, 'S', EStdKeyDevice3, '5' }, { "Brake (Square)", PAD_SQR, 'Z', '0', 0 }, { "Weapon (Circle)", PAD_CIR, 'E', '7', EStdKeyEnter },
#ifdef E6
    { "Back / Mirror (Tri.)", PAD_TRI, 'Q', EStdKeyBackspace, EStdKeyDevice1 },
#else
    { "Back / Mirror (Tri.)", PAD_TRI, 'Q', EStdKeyDevice1, '9' },
#endif
    { "Hop / Slide (R1)", PAD_R1, 'D', '3', EStdKeySpace }, { "Hop / Boost (L1)", PAD_L1, 'W', '1', 0 },
#ifdef E6
    { "Pause (Start)", PAD_START, 'P', EStdKeyDevice0, 0 },
#else
    { "Pause (Start)", PAD_START, EStdKeyDevice0, 'P', 0 },
#endif
    { "Select", PAD_SELECT, 'T', EStdKeyNkpAsterisk, 0 },
    { "Camera (L2)", PAD_L2, 'A', '2', 0 }, { "Camera 2 (R2)", PAD_R2, 'F', '8', 0 },
    { "Macro: left + nitro", PAD_MACL, 'N', 0, 0 }, { "Macro: right + nitro", PAD_MACR, 'M', 0, 0 } };
struct SCfg { TInt iMagic, iHud, iKey[KKeys], iSize, iAuto, iSound, iDirect, iVol, iCheat[12]; };                       /* iDirect 0 not tried, 1 being tried, 2 good, 3 not good */
enum { KSizes = 4 }; static const struct { const char *iN; TInt iW, iH; } KSize[KSizes] = { { "320x240", 320, 240 }, { "320x216", 320, 216 }, { "256x192", 256, 192 }, { "192x144", 192, 144 } };
static SCfg gCfg;
/* The game's own cheats (its CHEAT_ bits, src/u_game.c sets them); iBits 0: a choice of its own */
enum { KCheats = 10 };
static const struct { const char *iN; TInt iBits; } KCheat[KCheats] = { { "Endless weapon", 0 }, { "99 Wumpa fruit", 0x200 }, { "Super engine", 0x10000 }, { "Invisible kart", 0x8000 }, { "Super turbo pads", 0x100000 },
    { "Icy tracks", 0x80000 }, { "Super hard rivals", 0x200000 }, { "Turbo counter", 0x8000000 }, { "All characters", 0 }, { "All tracks", 0 } };
static const struct { const char *iN; TInt iBits; } KEndless[4] = { { "OFF", 0 }, { "Turbo", 0x800 }, { "Mask", 0x400 }, { "Bomb", 0x400000 } };
static TInt CheatsOn() { TInt n = 0; for (TInt i = 0; i < KCheats; i++) n += gCfg.iCheat[i] != 0; return n; }
enum { KArtW = 320, KArtH = 240 };
#ifdef E6
_LIT(KHintKeys, "OK: change     Backspace: back");
#else
_LIT(KHintKeys, "OK: change     Right soft key: back");
#endif
static void DefaultKeys() { for (TInt i = 0; i < KKeys; i++) gCfg.iKey[i] = KAct[i].iKey; }
static void KeyName(TInt k, TDes &o)
{
    static const struct { TInt iK; const char *iN; } n[] = { { 0, "-" }, { EStdKeyUpArrow, "Up" }, { EStdKeyDownArrow, "Down" }, { EStdKeyLeftArrow, "Left" }, { EStdKeyRightArrow, "Right" }, { EStdKeyDevice3, "OK" }, { EStdKeyDevice0, "Left soft" }, { EStdKeyDevice1, "Right soft" },
        { EStdKeyYes, "Call" }, { EStdKeyBackspace, "C / Del" }, { EStdKeyEnter, "Enter" }, { EStdKeySpace, "Space" }, { EStdKeyHash, "#" }, { EStdKeyNkpAsterisk, "*" }, { EStdKeyLeftShift, "Shift" }, { EStdKeyRightShift, "R. shift" }, { EStdKeyLeftFunc, "Fn" }, { EStdKeyRightFunc, "R. fn" },
        { EStdKeyLeftCtrl, "Ctrl" }, { EStdKeyRightCtrl, "R. ctrl" }, { EStdKeyLeftAlt, "Alt" }, { EStdKeyTab, "Tab" }, { EStdKeyComma, "," }, { EStdKeyFullStop, "." }, { EStdKeyIncVolume, "Vol +" }, { EStdKeyDecVolume, "Vol -" }, { EStdKeyApplication0, "Menu" } };
    for (TUint i = 0; i < sizeof n / sizeof *n; i++) if (n[i].iK == k) { o.Copy(TPtrC8((const TUint8 *)n[i].iN)); return; }
    if ((k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z')) { o.Zero(); o.Append(k); } else o.Format(_L("Key %d"), k);
}

/* ================================================================ what the engine asks the system for ================================================================ */
static RFs gFs, gFsSnd; static RFile gLog; static TBool gLogOn; static TBuf8<4096> gLogBuf; static char gDir[40]; 
static void LogOut() { if (gLogOn && gLogBuf.Length()) { gLog.Write(gLogBuf); gLog.Flush(); gLogBuf.Zero(); } }
static void LogPart(const char *s) { TPtrC8 p((const TUint8 *)s); if (gLogBuf.Length() + p.Length() + 2 > gLogBuf.MaxLength()) LogOut(); if (p.Length() < 1000) gLogBuf.Append(p); }
static void LogLine(const char *s) { LogPart(s); LogPart("\r\n"); }
extern "C" void plat_log(const char *s) { LogPart(s); LogOut(); }
static void Wake() { TRequestStatus *s = gWait; if (!s) return; gWait = 0; RThread t; if (t.Open(gUiId) == KErrNone) { t.RequestComplete(s, KErrNone); t.Close(); } }
static void SetMsg(const char *s) { TInt i; for (i = 0; s[i] && i < (TInt)sizeof gMsg - 2; i++) gMsg[i] = s[i]; gMsg[i] = 0; }
static void Fail(const char *s) { plat_log(s); plat_log("\r\n"); SetMsg(s); Wake(); }
static TInt Name(const char *s, TDes &o) { for (o.Zero(); *s; s++) { if (*s == '/' && o.Length() && o[o.Length() - 1] == '\\') continue; if (o.Length() >= o.MaxLength()) return KErrBadName; o.Append(*s == '/' ? '\\' : *s); } return KErrNone; }
enum { KFiles = 24 }; static RFile gFile[KFiles]; static TUint8 gUsed[KFiles];
extern "C" int p_open(const char *path, int mode)
{
    TFileName n; TInt i, r; if (Name(path, n)) return -1; gFileLock.Wait(); for (i = 0; i < KFiles && gUsed[i]; i++) {} if (i < KFiles) gUsed[i] = 1; gFileLock.Signal(); if (i == KFiles) return -1;
    RFs &fs = RThread().Id() == gSndId ? gFsSnd : gFs;                                                 /* a file belongs to the thread that opened it */
    if (mode == 1) r = gFile[i].Replace(fs, n, EFileWrite); else r = gFile[i].Open(fs, n, mode ? EFileWrite : EFileRead | EFileShareReadersOnly); if (r) { gUsed[i] = 0; return -1; } return i;
}
extern "C" int p_read(int h, int pos, void *d, int n) { TPtr8 p((TUint8 *)d, n); return gFile[h].Read(pos, p, n) ? -1 : p.Length(); }
extern "C" int p_write(int h, int pos, const void *d, int n) { return gFile[h].Write(pos, TPtrC8((const TUint8 *)d, n), n) ? -1 : n; }
extern "C" int p_size(int h) { TInt n = 0; gFile[h].Size(n); return n; }
extern "C" void p_close(int h) { gFile[h].Close(); gUsed[h] = 0; }
extern "C" int p_remove(const char *path) { TFileName n; return Name(path, n) || gFs.Delete(n) ? -1 : 0; }
extern "C" int p_rename(const char *a, const char *b) { TFileName n, m; if (Name(a, n) || Name(b, m)) return -1; return gFs.Replace(n, m) ? -1 : 0; }
extern "C" int p_mkdir(const char *path) { TFileName n; if (Name(path, n) || n.Length() > 250) return -1; if (n.Length() && n[n.Length() - 1] != '\\') n.Append('\\'); return gFs.MkDirAll(n) ? -1 : 0; }
extern "C" int p_stat(const char *path, int *size)
{
    TFileName n; TEntry e; if (Name(path, n)) return 0; if (n.Length() && n[n.Length() - 1] == '\\') n.SetLength(n.Length() - 1); if (n.Length() == 2) return 2;
    if (gFs.Entry(n, e)) return 0; if (size) *size = e.iSize; return e.IsDir() ? 2 : 1;
}
static void ListL(const TDesC &n, char *o, int cap, int &len) { CDir *d = 0; User::LeaveIfError(gFs.GetDir(n, KEntryAttDir | KEntryAttNormal, ESortByName, d)); for (TInt i = 0; i < d->Count(); i++) { const TDesC &e = (*d)[i].iName; if (len + e.Length() + 1 >= cap) break; for (TInt k = 0; k < e.Length(); k++) o[len++] = (char)e[k]; o[len++] = 0; } delete d; }
extern "C" int p_list(const char *path, char *o, int cap) { TFileName n; int len = 0; if (Name(path, n)) return 0; if (n.Length() && n[n.Length() - 1] != '\\') n.Append('\\'); TRAPD(e, ListL(n, o, cap, len)); (void)e; return len; }
extern "C" void *p_alloc(unsigned n) { void *p = User::Alloc(n); if (!p) { char b[60]; rt_fmt(b, "no memory for %u bytes\r\n", n); plat_log(b); } return p; }
extern "C" void p_free(void *p) { User::Free(p); }
extern "C" void p_exit(int code)                            /* only the game's thread comes here */
{
    char b[80]; if (code && !gMsg[0]) { rt_fmt(b, "The game stopped (%d). Details are in log.txt.", code); Fail(b); } LogOut(); gDone = 1; Wake(); for (;;) User::After(1000000);
}
static TUint64 Ticks() { static TUint32 last; static TUint64 sum; TUint32 now = User::FastCounter(); sum += now - last; last = now; return sum; }
static TInt Freq() { static TInt f; if (!f && (HAL::Get(HALData::EFastCounterFrequency, f) || f <= 0)) f = 1000; return f; }
static TUint64 Real() { return Ticks() * 1000000 / (TUint)Freq(); }                                    /* game's thread only */
static TUint64 gAway;                                       /* time spent in the background: does not exist for the game */
extern "C" unsigned long long plat_us(void) { return Real() - gAway; }
static u32 p_usui() { return (u32)((TUint64)User::FastCounter() * 1000000 / (TUint)Freq()); }
static u32 gIdle;
extern "C" void plat_snd_wait(void) { User::AfterHighRes(1000); }
extern "C" void plat_sleep_us(unsigned us) { TUint64 a = Real(); gStage = 4; User::AfterHighRes(us > 50000 ? 50000 : us); gStage = 1; gIdle += (u32)(Real() - a); }
extern "C" unsigned plat_buttons(void) { return gKeys; }
extern "C" int plat_quit(void) { return gQuit; }
extern "C" void snd_lock(void) { gLock.Wait(); }
extern "C" void snd_unlock(void) { gLock.Signal(); }
extern "C" void plat_present(const unsigned short *px, int w, int h, int st)
{
    static TInt pics, lines, told; static u32 t0, wait, worst, last; char b[200]; TUint64 a; gStage = 2; gBeat++;
    if (gPause) { LogOut(); a = Real(); while (gPause && !gQuit) User::After(50000); gAway += Real() - a; pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = 0; last = 0; } if (gQuit) return;
    gPic.px = px; gPic.w = w; gPic.h = h; gPic.st = st; a = Real(); Wake(); while (gShown.Wait(300000) == KErrTimedOut && !gQuit) Wake(); u32 now = (u32)plat_us(); wait += (u32)(Real() - a);
    if (last && now - last > worst) worst = now - last; last = now;
    if (++pics == 64) {
        u32 e = now - t0; if (!e) e = 1; gFps = (64000000u + e / 2) / e; gMs = e > gIdle ? (e - gIdle) / 64000 : 0;
        rt_fmt(b, "level %d: %d fps, busy %d ms, worst %d ms, screen %d us, free %d K", game_level(), gFps, gMs, worst / 1000, wait / 64, 0); TInt m = 0; HAL::Get(HALData::EMemoryRAMFree, m); rt_fmt(b, "level %d: %d fps, busy %d ms, worst %d ms, screen %d us, free %d K, volume %d (keys %d, error %d)", game_level(), gFps, gMs, worst / 1000, wait / 64, m >> 10, gVol, gVolCmds, gVolErr); LogLine(b);
        if (gUs[4] && !told) { told = 1; rt_fmt(b, "screen: mode %d; bitmap %d us, direct %d us (error %d), 32 bit bitmap %d us -> %s", gUs[0], gUs[1], gUs[2], gUs[5], gUs[3], gUs[4] == 2 ? "direct" : gUs[4] == 3 ? "32 bit" : "bitmap"); LogLine(b); }
        if (++lines % 4 == 0 || lines < 12) LogOut(); pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = 0;
    }
    gStage = 1;
}

/* ================================================================ the game's thread ================================================================ */
static TUint8 *gTop, *gLow;
static void Info(const char *s, HALData::TAttribute a) { TInt v = -1; char b[60]; HAL::Get(a, v); rt_fmt(b, "%s %d", s, (int)v); LogLine(b); }
static TBool FindData()
{
    static const char d[] = "efcg"; char b[60]; int z;
    for (TInt i = 0; d[i]; i++) { rt_fmt(gDir, "%c:/data/ctr", d[i]); rt_fmt(b, "%s/assets/BIGFILE.BIG", gDir); if (p_stat(b, &z) == 1) return ETrue; } return EFalse;
}
static void Run()
{
    char b[200]; TBuf<60> n; if (gFs.Connect()) return; if (!FindData()) { Fail("The game data was not found. Copy the folder ctr into the folder Data of the memory card (E:\\Data\\ctr\\assets\\BIGFILE.BIG)."); return; }
    rt_fmt(b, "%s/log.txt", gDir); Name(b, n); gLogOn = gLog.Replace(gFs, n, EFileWrite | EFileShareAny) == KErrNone;
    LogLine("CTR S60v3 " VERSION); Info("machine", HALData::EMachineUid); Info("cpu kHz", HALData::ECPUSpeed); Info("free memory", HALData::EMemoryRAMFree); const TInt z = gCfg.iSize; g_optW = KSize[z].iW; g_optH = KSize[z].iH; g_optAuto = gCfg.iAuto;
    g_optCheat = KEndless[gCfg.iCheat[0]].iBits; for (TInt k = 1; k < KCheats; k++) if (gCfg.iCheat[k]) g_optCheat |= KCheat[k].iBits; g_optUnlock = (gCfg.iCheat[8] ? 1 : 0) | (gCfg.iCheat[9] ? 2 : 0);
    rt_fmt(b, "picture %s, auto gas %d, cheats %x %d, sound %d, direct screen %d, clock %d Hz, stack %x..%x, ctr_run at %x", KSize[z].iN, gCfg.iAuto, g_optCheat, g_optUnlock, gCfg.iSound, gCfg.iDirect, Freq(), (u32)gLow, (u32)gTop, (u32)&ctr_run); LogLine(b); LogOut();
    Ticks(); gStage = 1; TInt r = ctr_run(gDir); rt_fmt(b, "The game ended (%d).", r); if (r) Fail(r == 2 ? "Some game files are missing in the folder ctr\\assets. Details are in log.txt." : b); LogLine(b); LogOut();
}
static TInt Game(TAny *) { CTrapCleanup *c = CTrapCleanup::New(); TThreadStackInfo i; if (RThread().StackInfo(i) == KErrNone) { gTop = (TUint8 *)i.iBase; gLow = (TUint8 *)i.iLimit; } Run(); if (gLogOn) gLog.Close(); gFs.Close(); delete c; gDone = 1; Wake(); return 0; }

/* ================================================================ sound ================================================================ */
class CSound : public CBase, public MMdaAudioOutputStreamCallback
{
public:
    ~CSound() { Off(); delete iStream; }
    void On() { iWant = ETrue; iLast = 0; OpenStream(); }
    void Off() { iWant = EFalse; if (iStream && iState) iStream->Stop(); iState = 0; }
    void Poll()                                             /* ten times a second */
    {
        if (!iWant) return; if (gCfg.iSound && !iState && ++iTry > 20) { iTry = 0; OpenStream(); } if (iVol != gVol) { iVol = gVol; if (iStream && iState == 2) iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); }
        if (iState != 2) {                                  /* no sound from the phone: the game's speech and music go on silently, the game waits for their ends */
            u32 t = p_usui(); if (!iLast) iLast = t; TInt n = 0; while (t - iLast >= 23220 && n++ < 10) { snd_render(iBuf[0], KLen); iLast += 23220; } if (n > 9) iLast = t;
        } else iLast = 0;
    }
    TInt iErr, iMono;
private:
    void OpenStream()
    {
        if (iState || !gCfg.iSound) return; delete iStream; iStream = 0; TRAPD(e, iStream = CMdaAudioOutputStream::NewL(*this, EMdaPriorityNormal, EMdaPriorityPreferenceTime)); if (e) { iErr = e; return; }
        iSet.Query(); iSet.iSampleRate = TMdaAudioDataSettings::ESampleRate22050Hz; iSet.iChannels = TMdaAudioDataSettings::EChannelsStereo; iSet.iFlags = TMdaAudioDataSettings::ENoNetworkRouting; iState = 1; iStream->Open(&iSet);
    }
    void MaoscOpenComplete(TInt e)
    {
        if (e || !iWant) { iErr = e; iState = 0; return; } iMono = 0;
        TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsStereo)); if (e) { iErr = e; iMono = 1; TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsMono)); }
        iVol = gVol; iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); iState = 2; for (TInt i = 0; i < KBufs; i++) Feed(i);
    }
    void MaoscBufferCopied(TInt e, const TDesC8 &d) { if (e || iState != 2) return; for (TInt i = 0; i < KBufs; i++) if (d.Ptr() == (const TUint8 *)iBuf[i]) Feed(i); }
    void MaoscPlayComplete(TInt e) { iErr = e; iState = 0; iTry = 15; }
    void Feed(TInt i)
    {
        TInt16 *b = iBuf[i]; if (gPause) Mem::FillZ(b, sizeof iBuf[i]); else { snd_render(b, KLen); TInt v = gVol; if (v < 80) { v = v * v * 256 / 6400; for (TInt k = 0; k < KLen * 2; k++) b[k] = (TInt16)(b[k] * v >> 8); } }          /* below 80 the samples themselves get quieter, whatever the phone does with its own volume */
        if (iMono) for (TInt k = 0; k < KLen; k++) b[k] = (TInt16)((b[k * 2] + b[k * 2 + 1]) >> 1);
        iDes[i].Set((const TUint8 *)b, iMono ? KLen * 2 : KLen * 4); TRAP_IGNORE(iStream->WriteL(iDes[i]));
    }
    enum { KBufs = 5, KLen = 512 };
    CMdaAudioOutputStream *iStream; TMdaAudioDataSettings iSet; TInt16 iBuf[KBufs][KLen * 2]; TPtrC8 iDes[KBufs]; TInt iState, iTry, iVol; u32 iLast; TBool iWant;
};

/* The sound has a thread of its own. The same thread watches the game's: every 100 ms it notes where that is and copies the top of its stack,
   so that a crash or a standstill can be written down with its place (map the addresses with ctr.map, "ctr_run at" gives the shift). */
class CBeat : public CActive
{
public:
    CBeat() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); iT.CreateLocal(); iSound.On(); Next(); } ~CBeat() { Cancel(); iT.Close(); }
private:
    struct TArmRegs { TUint32 iR[18]; };
    void Next() { iT.After(iStatus, 100000); SetActive(); } void DoCancel() { iT.Cancel(); }
    void RunL()
    {
        if (gQuit || gDone) { iSound.Off(); CActiveScheduler::Stop(); return; }
        if (gGame.ExitType() != EExitPending) {             /* the game's thread is dead: say so instead of showing a frozen picture */
            Report("DIED"); TBuf8<30> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); char b[190]; rt_fmt(b, "The game stopped because of an error (%s %d). Please send log.txt and crash.txt from the folder Data\\ctr. Press a key to leave.", (const char *)c.Ptr(), (int)gGame.ExitReason()); SetMsg(b); gDone = 1; Wake(); iSound.Off(); CActiveScheduler::Stop(); return;
        }
        Sample(); if (iPaused != gPause) { iPaused = gPause; if (iPaused) iSound.Off(); else iSound.On(); } iSound.Poll();
        if (gBeat != iLast || gPause || !gBeat) { iLast = gBeat; iStill = 0; } else if (++iStill == 100) Report("STANDS STILL"); Next();
    }
    void Sample()                                           /* the thread is alive here, so its stack can be read */
    {
        TArmRegs r; TPckg<TArmRegs> p(r); Mem::FillZ(&r, sizeof r); gGame.Context(p); if (!r.iR[15]) return; u32 *e = iSeen[iSeenN++ & 7]; e[0] = r.iR[15]; e[1] = r.iR[14]; e[2] = r.iR[13];
        TUint8 *s = (TUint8 *)r.iR[13]; if (!gTop || ((u32)s & 3) || s < gLow || s >= gTop) return; iStkN = Min((gTop - s) / 4, (TInt)KWords); Mem::Copy(iStk, s, iStkN * 4);
    }
    void Put(RFile &f, const char *s) { f.Write(TPtrC8((const TUint8 *)s)); }
    void Report(const char *why)
    {
        RFile f; TBuf<60> n; char b[240]; TArmRegs r; TPckg<TArmRegs> p(r); TInt i, k; rt_fmt(b, "%s/crash.txt", gDir); Name(b, n); if (f.Replace(gFsSnd, n, EFileWrite)) return;
        Mem::FillZ(&r, sizeof r); gGame.Context(p); { TBuf8<40> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); rt_fmt(b, "CTR " VERSION " %s: picture %d, level %d, game stage %d, screen stage %d, waiting %d; exit type %d, %s %d; sound error %d, mono %d\r\n", why, gBeat, game_level(), gStage, gUiStage, gWait ? 1 : 0, (int)gGame.ExitType(), (const char *)c.Ptr(), (int)gGame.ExitReason(), iSound.iErr, iSound.iMono); Put(f, b); }
        rt_fmt(b, "ctr_run at %x\r\n", (u32)&ctr_run); Put(f, b); for (i = 0; i < 17; i++) { rt_fmt(b, " %s%d %x", i == 13 ? "sp r" : i == 14 ? "lr r" : i == 15 ? "pc r" : "r", i, (u32)r.iR[i]); Put(f, b); }
        Put(f, "\r\nseen (pc lr sp), oldest first:"); for (i = 0; i < 8; i++) { u32 *e = iSeen[(iSeenN + i) & 7]; rt_fmt(b, "\r\n %x %x %x", e[0], e[1], e[2]); Put(f, b); }
        u32 code = (u32)&ctr_run; Put(f, "\r\nstack at the last look, addresses of code:\r\n"); for (i = k = 0; i < iStkN && k < 80; i++) if (iStk[i] - (code - 0x180000) < 0x300000) { rt_fmt(b, " [%d] %x", i, iStk[i]); Put(f, b); k++; }
        Put(f, "\r\nlog not yet written:\r\n"); if (gLogBuf.Length()) f.Write(gLogBuf); f.Flush(); f.Close();
    }
    enum { KWords = 512 }; RTimer iT; CSound iSound; TInt iLast, iStill, iPaused, iSeenN, iStkN; u32 iSeen[8][3], iStk[KWords];
};
static TInt SoundThread(TAny *)
{
    gSndId = RThread().Id(); gFsSnd.Connect(); CTrapCleanup *c = CTrapCleanup::New(); CActiveScheduler *a = new CActiveScheduler; CActiveScheduler::Install(a); CBeat *b = 0; TRAPD(e, b = new (ELeave) CBeat); if (!e) { CActiveScheduler::Start(); delete b; } delete a; delete c; gFsSnd.Close(); gSndDone = 1; return 0;
}
static void StopSound() { if (!gSndOn) return; for (TInt i = 0; i < 60 && !gSndDone; i++) User::After(20000); if (!gSndDone) gSnd.Kill(0); gSnd.Close(); gSndOn = 0; }

/* ================================================================ screen and launcher ================================================================ */
class CView : public CCoeControl, public MRemConCoreApiTargetObserver, public MDirectScreenAccess
{
    class CReady : public CActive {                         /* the game has a picture (or has ended) */
    public: CReady(CView &v) : CActive(EPriorityHigh), iV(v) { CActiveScheduler::Add(this); } ~CReady() { Cancel(); } void Arm() { iStatus = KRequestPending; SetActive(); gWait = &iStatus; }
        void RunL() { iV.ReadyL(); } void DoCancel() { TRequestStatus *s = &iStatus; if (gWait) { gWait = 0; User::RequestComplete(s, KErrCancel); } } CView &iV; };
    class CUpd : public CActive { public: CUpd() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); } ~CUpd() { Cancel(); } void Go(CDirectScreenBitmap *d) { d->EndUpdate(iStatus); SetActive(); } void RunL() {} void DoCancel() {} };        /* cancelling waits until the picture has arrived */
    enum TPage { EMain, EKeys, ECheats, EGame };
public:
    void ConstructL()
    {
        CreateWindowL(); SetExtentToWholeScreen(); TSize s = iCoeEnv->ScreenDevice()->SizeInPixels(); iBig = Min(s.iWidth, s.iHeight) >= 480;  iSize = iBig ? TSize(640, 480) : TSize(320, 240);
        iBmp = new (ELeave) CFbsBitmap; User::LeaveIfError(iBmp->Create(iSize, EColor64K)); iDev = CFbsBitmapDevice::NewL(iBmp); User::LeaveIfError(iDev->CreateContext(iGc)); TDisplayMode m = iCoeEnv->ScreenDevice()->DisplayMode(); gUs[0] = m; if (m == EColor16MU || m == EColor16MA || m == EColor16M) { iBmp32 = new (ELeave) CFbsBitmap; if (iBmp32->Create(iSize, EColor16MU)) { delete iBmp32; iBmp32 = 0; } } 
        LoadCfg(); LoadArt(); Paint(); ActivateL();
        TRAPD(ve, VolumeKeysL()); gVolErr = ve;
    }
    ~CView()
    {
        gQuit = 1; gPause = 0; if (iOn) { for (TInt i = 0; i < 150 && !gDone; i++) { gShown.Signal(); User::After(20000); } StopSound(); if (!gDone) gGame.Kill(0); gGame.Close(); }
        if (gCfg.iDirect == 1) { gCfg.iDirect = 0; SaveCfg(); }                                       /* left before the test was over: no verdict */
        delete iRep; delete iRem; delete iUpd; delete iDirect;
        delete iReady; if (iDsa) { iDsa->Cancel(); delete iDsa; } delete iGc; delete iDev; delete iBmp; delete iBmp32; delete iArt[0]; delete iArt[1];
    }
    void Front(TBool f) { gKeys = 0; iFront = f; if (!f && iRep) iRep->Cancel(); if (iPage != EGame) return; gPause = !f; if (f) DrawNow(); }
    TKeyResponse OfferKeyEventL(const TKeyEvent &k, TEventCode t)
    {
        TInt c = k.iScanCode; if (c == EStdKeyNo) return EKeyWasNotConsumed;
        if (iPage == EGame) {
            if (gMsg[0]) { if (t == EEventKeyDown) ExitL(); return EKeyWasConsumed; }
            TInt b = 0, i; for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) b |= KAct[i].iBit;
            if (!b) for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == KAct[i].iKey && (KAct[i].iAlt == c || KAct[i].iAlt2 == c)) b |= KAct[i].iBit;
            if (t == EEventKeyDown) { gKeys |= b; if (!b && c == EStdKeyIncVolume) { Volume(1); SaveCfg(); } if (!b && c == EStdKeyDecVolume) { Volume(-1); SaveCfg(); } if (!b && (c == EStdKeyYes || c == 'H')) { gHud = !gHud; gCfg.iHud = gHud; SaveCfg(); } }
            else if (t == EEventKeyUp) gKeys &= ~b; return EKeyWasConsumed;
        }
        if (t != EEventKeyDown) return EKeyWasConsumed;
        TBool ok = c == EStdKeyDevice3 || c == EStdKeyEnter || c == EStdKeyDevice0, back = c == EStdKeyDevice1 || c == EStdKeyBackspace; TInt rows = iPage == EMain ? 8 : iPage == ECheats ? KCheats + 2 : KKeys + 2, d = c == EStdKeyLeftArrow ? -1 : ok || c == EStdKeyRightArrow ? 1 : 0;
        if (iGrab) {                                        /* the next key pressed belongs to this action; an action that had it gets the old one */
            TInt old = gCfg.iKey[iSel]; for (TInt i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) gCfg.iKey[i] = old; gCfg.iKey[iSel] = c; iGrab = EFalse; SaveCfg();
        } else if (c == EStdKeyUpArrow) iSel = (iSel + rows - 1) % rows; else if (c == EStdKeyDownArrow) iSel = (iSel + 1) % rows;
        else if (d && iPage == EMain && iSel >= 1 && iSel <= 4) { if (iSel == 1) gCfg.iSize = (gCfg.iSize + KSizes + d) % KSizes; else if (iSel == 2) gCfg.iAuto ^= 1; else if (iSel == 3) { if (ok && gVol == 100) gVol = -10; Volume(d); } else { gHud = !gHud; gCfg.iHud = gHud; } SaveCfg(); }
        else if (d && iPage == ECheats && iSel < KCheats) { if (iSel) gCfg.iCheat[iSel] ^= 1; else gCfg.iCheat[0] = (gCfg.iCheat[0] + d) & 3; SaveCfg(); }
        else if (back) { if (iPage == EMain) { ExitL(); return EKeyWasConsumed; } iSel = iPage == ECheats ? 6 : 5; iPage = EMain; }
        else if (ok) {
            if (iPage == EMain) { if (iSel == 0) { PlayL(); return EKeyWasConsumed; } if (iSel == 7) { ExitL(); return EKeyWasConsumed; } iPage = iSel == 6 ? ECheats : EKeys; iSel = iTop = 0; }
            else if (iPage == ECheats) { if (iSel == KCheats) { Mem::FillZ(gCfg.iCheat, sizeof gCfg.iCheat); SaveCfg(); } else { iPage = EMain; iSel = 6; } }
            else if (iSel < KKeys) iGrab = ETrue; else if (iSel == KKeys) { DefaultKeys(); SaveCfg(); } else { iPage = EMain; iSel = 5; }
        }
        Paint(); DrawNow(); return EKeyWasConsumed;
    }
    void ReadyL()
    {
        gUiStage = 1;
        if (gDone && !gMsg[0]) {                            /* the game was ended from its own menu. Leaving the application from inside an active object is what used to crash: close what is open and end the process */
            StopSound();
            delete iUpd; iUpd = 0; delete iDirect; iDirect = 0;
            if (iDsa) iDsa->Cancel(); iCoeEnv->WsSession().Flush(); RProcess().Kill(KErrNone); return;
        }
        iReady->Arm(); if (gMsg[0]) { Message(); DrawNow(); return; }
        if (!gPause) {
            /* Two ways to the screen: a bitmap that the system copies, or straight into the memory of the display. Both are timed for a while on this phone, then the faster one stays */
            u32 t = p_usui(); TInt z = iBig ? 2 : 1; RRegion *g = iDsaOn ? iDsa->DrawingRegion() : 0; TRect r(Place(), iSize); TBool whole = g && g->Count() == 1 && (*g)[0].Contains(r.iTl) && (*g)[0].Contains(r.iBr - TPoint(1, 1)), direct = whole && iDirect && (iPics < 90 ? iPics / 10 % 3 == 1 : gUs[4] == 2), wide = whole && !direct && iBmp32 && (iPics < 90 ? iPics / 10 % 3 == 2 : gUs[4] == 3);
            TAcceleratedBitmapInfo a; if (direct) { gUiStage = 2; iUpd->Cancel(); TInt e = iDirect->BeginUpdate(a); TInt bits = e ? 0 : TDisplayModeUtils::NumDisplayModeBitsPerPixel(a.iDisplayMode); if (e || !a.iAddress || (bits != 32 && bits != 16) || a.iSize.iWidth < iSize.iWidth || a.iSize.iHeight < iSize.iHeight) { gUs[5] = e ? e : -1000 - bits; delete iUpd; iUpd = 0; delete iDirect; iDirect = 0; direct = EFalse; gCfg.iDirect = 3; SaveCfg(); } }
            if (direct) {
                gUiStage = 3; TUint8 *p = a.iAddress; TInt l = a.iLinePitch; if (TDisplayModeUtils::NumDisplayModeBitsPerPixel(a.iDisplayMode) == 32) { ct_show(p, l, 32, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar((u32 *)p, l / 4, (u32)0xff40ff40, (u32)0xff404040); if (gHud) { Digits((u32 *)p, l / 4, 2 * z, gFps, (u32)0xff00ff00); Digits((u32 *)p, l / 4, 20 * z, gMs, (u32)0xff00ff00); } }
                else { ct_show(p, l, 16, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar((TUint16 *)p, l / 2, (TUint16)0x47e8, (TUint16)0x4208); if (gHud) { Digits((TUint16 *)p, l / 2, 2 * z, gFps, (TUint16)0x07e0); Digits((TUint16 *)p, l / 2, 20 * z, gMs, (TUint16)0x07e0); } }
                gShown.Signal(); gUiStage = 4; iUpd->Go(iDirect);
            } else if (wide) {                              /* the bitmap has the display's own pixels, the system only has to copy it */
                gUiStage = 10; iBmp32->LockHeap(); u32 *d = (u32 *)iBmp32->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(iSize.iWidth, EColor16MU); ct_show(d, p, 32, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar(d, p / 4, (u32)0xff40ff40, (u32)0xff404040); if (gHud) { Digits(d, p / 4, 2 * z, gFps, (u32)0xff00ff00); Digits(d, p / 4, 20 * z, gMs, (u32)0xff00ff00); } iBmp32->UnlockHeap(); gShown.Signal();
                gUiStage = 11; iDsa->Gc()->BitBlt(r.iTl, iBmp32); iDsa->ScreenDevice()->Update();
            } else {
                gUiStage = 5; iBmp->LockHeap(); TUint16 *d = (TUint16 *)iBmp->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(iSize.iWidth, EColor64K); ct_show(d, p, 16, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar(d, p / 2, (TUint16)0x47e8, (TUint16)0x4208); if (gHud) { Digits(d, p / 2, 2 * z, gFps, (TUint16)0x07e0); Digits(d, p / 2, 20 * z, gMs, (TUint16)0x07e0); } iBmp->UnlockHeap(); gShown.Signal();
                gUiStage = 6; if (whole) { iDsa->Gc()->BitBlt(r.iTl, iBmp); iDsa->ScreenDevice()->Update(); } else DrawNow();
            }
            if (whole && iPics < 90) {
                if (iPics % 10 > 1) iSum[iPics / 10 % 3] += p_usui() - t;
                if (++iPics == 90) {
                    gUs[1] = iSum[0] / 24; gUs[2] = iSum[1] / 24; gUs[3] = iSum[2] / 24; gUs[4] = 1; u32 m = iSum[0]; if (iDirect && iSum[1] < m) { m = iSum[1]; gUs[4] = 2; } if (iBmp32 && iSum[2] < m) gUs[4] = 3;
                    if (iDirect) { gCfg.iDirect = gUs[4] == 2 ? 2 : 3; SaveCfg(); if (gUs[4] != 2) { delete iUpd; iUpd = 0; delete iDirect; iDirect = 0; } }
                }
            }
            gUiStage = 7;
        } else { gShown.Signal(); gUiStage = 8; return; }
        if ((++iCount & 63) == 0) User::ResetInactivityTime(); gUiStage = 9;
    }
#ifdef E6
    void HandlePointerEventL(const TPointerEvent &e)        /* launcher: a touched line is chosen and pressed; the left half of a value goes down, the right half up */
    {
        if (e.iType != TPointerEvent::EButton1Down) return; if (iPage == EGame) { if (gMsg[0]) ExitL(); return; } if (iGrab) { iGrab = EFalse; Paint(); DrawNow(); return; }
        TPoint p = e.iPosition - Place(); TInt z = iBig ? 2 : 1, x = p.iX / z, y = p.iY / z, i = -1; TKeyEvent k; Mem::FillZ(&k, sizeof k); k.iScanCode = EStdKeyDevice3;
        if (iPage == EMain) { if (x >= 152 && y >= 46 && y < 46 + 8 * 21) i = (y - 46) / 21; if (i == 1 || i == 3) k.iScanCode = x < 275 ? EStdKeyLeftArrow : EStdKeyRightArrow; }
        else { const TInt rows = (iPage == ECheats ? (TInt)KCheats : (TInt)KKeys) + 2; if (y >= 212) { iSel = Min(iTop + 11, rows - 1); Paint(); DrawNow(); return; } if (y < 38) { iSel = Max(iTop - 4, 0); Paint(); DrawNow(); return; } i = iTop + (y - 41) / 21; if (i >= rows || i > iTop + 7) i = -1; }
        if (i >= 0) { iSel = i; OfferKeyEventL(k, EEventKeyDown); }
    }
#endif
private:
    TPoint Place() const { TSize s = Rect().Size(); return TPoint((s.iWidth - iSize.iWidth) / 2, (s.iHeight - iSize.iHeight) / 2); }
    /* The volume keys of the E72 and most other phones are no keys for a program: they come from the remote control server. A short press is a click, a long one press and release */
    void VolumeKeysL() { iFront = ETrue; iRep = CPeriodic::NewL(CActive::EPriorityStandard); iRem = CRemConInterfaceSelector::NewL(); CRemConCoreApiTarget::NewL(*iRem, *this); iRem->OpenTargetL(); }
    void MrccatoCommand(TRemConCoreApiOperationId o, TRemConCoreApiButtonAction a)
    {
        TInt d = o == ERemConCoreApiVolumeUp ? 1 : o == ERemConCoreApiVolumeDown ? -1 : 0; if (!d) return; gVolCmds++; TBool held = iRep->IsActive(); iRep->Cancel(); if (!iFront) return;
        if (a == ERemConCoreApiButtonPress) { iDir = d; iReps = 0; Volume(d); iRep->Start(400000, 150000, TCallBack(Again, this)); return; }
        if (a == ERemConCoreApiButtonClick && !held) Volume(d); SaveCfg();
    }
    static TInt Again(TAny *p) { CView *v = (CView *)p; v->Volume(v->iDir); if (++v->iReps >= 10) { v->iRep->Cancel(); v->SaveCfg(); } return 1; }
    /* no sound at all at 0 when the game starts; the stream is opened later when it is turned up */
    void Volume(TInt d) { gVol = Max(0, Min(100, gVol + d * 10)); gCfg.iVol = gVol; if (iPage != EGame || gVol) gCfg.iSound = gVol > 0; iVolT = p_usui(); iVolOn = ETrue; if (iPage != EGame) { Paint(); DrawNow(); } }
    template <class T> void Bar(T *d, TInt w, T on, T off)                                                           /* ten steps at the top for a moment after the volume was changed */
    {
        if (!iVolOn) return; if (p_usui() - iVolT > 1500000) { iVolOn = EFalse; return; }
        TInt z = iBig ? 2 : 1, x0 = iSize.iWidth / 2 - 51 * z; for (TInt y = 0; y < 12 * z; y++) for (TInt x = 0; x < 102 * z; x++) { TInt i = x / z - 1, k = i / 10; d[(y + 4 * z) * w + x0 + x] = i >= 0 && i < 100 && i % 10 > 0 && i % 10 < 9 && y >= 2 * z && y < 10 * z ? k < gVol / 10 ? on : off : (T)(sizeof(T) == 4 ? 0xff000000u : 0); }
    }
    void ExitL() { gQuit = 1; static_cast<CAknAppUi *>(iCoeEnv->AppUi())->ProcessCommandL(EEikCmdExit); }
    void Draw(const TRect &) const { CWindowGc &gc = SystemGc(); TRect r(Place(), iSize); if (r != Rect()) { gc.SetBrushColor(KRgbBlack); gc.SetBrushStyle(CGraphicsContext::ESolidBrush); gc.Clear(); } gc.BitBlt(r.iTl, iPage == EGame && iShow && !gMsg[0] ? iShow : iBmp); }
    template <class T> void Digits(T *d, TInt w, TInt x, TInt v, T c)                                                 /* small green number: pictures per second, milliseconds per step */
    {
        static const TUint16 f[10] = { 0x7b6f, 0x2492, 0x73e7, 0x79e7, 0x49ed, 0x79cf, 0x7bcf, 0x4927, 0x7bef, 0x79ef }; TInt z = iBig ? 2 : 1; if (v > 999) v = 999; if (v < 0) v = 0;
        TInt k[3] = { v / 100, v / 10 % 10, v % 10 }; for (TInt y = 0; y < 7 * z; y++) for (TInt i = 0; i < 14 * z; i++) d[(y + 2 * z) * w + x + i] = 0;
        for (TInt j = v > 99 ? 0 : 1; j < 3; j++) for (TInt y = 0; y < 5 * z; y++) for (TInt i = 0; i < 3 * z; i++) if (f[k[j]] >> (y / z * 3 + i / z) & 1) d[(y + 3 * z) * w + x + (1 + j * 4) * z + i] = c;
    }
    void CfgName(TDes &n) { n.Copy(_L("C:\\Data\\ctr.cfg")); }
    void LoadCfg()
    {
        TBuf<40> n; CfgName(n); RFile f; Mem::FillZ(&gCfg, sizeof gCfg); DefaultKeys(); gCfg.iMagic = KMagic; gCfg.iSound = 1; gCfg.iVol = 80; gCfg.iSize = User::SetFloatingPointMode(EFpModeRunFast) == KErrNone ? 1 : 2;                     /* phones without a float unit are the slow ones (369 MHz) */
        if (f.Open(iCoeEnv->FsSession(), n, EFileRead) == KErrNone) {
            SCfg c = gCfg; TPckg<SCfg> p(c); TInt b[KKeys1 + 7]; Mem::FillZ(b, sizeof b); TInt r = f.Read(p); if (!r && p.Length() == sizeof c && c.iMagic == KMagic) gCfg = c;
            else if (!r && p.Length() >= (TInt)sizeof b - 4) {                              /* 0.1 to 0.3: two keys less, 0.1 and 0.2 without volume, no cheats */
                b[KKeys1 + 6] = 80; TPtr8 q((TUint8 *)b, sizeof b); if (!f.Read(0, q) && b[0] == KMagic1) {
                    gCfg.iHud = b[1]; TInt i, k; for (i = 0; i < KKeys1; i++) gCfg.iKey[i] = b[2 + i]; for (k = KKeys1; k < KKeys; k++) for (i = 0; i < KKeys1; i++) if (gCfg.iKey[i] == gCfg.iKey[k]) gCfg.iKey[k] = 0;
                    TInt *o = b + 2 + KKeys1; gCfg.iSize = o[0]; gCfg.iAuto = o[1]; gCfg.iSound = o[2]; gCfg.iDirect = o[3]; gCfg.iVol = o[4]; } }
            f.Close(); }
        if (gCfg.iSize < 0 || gCfg.iSize >= KSizes) gCfg.iSize = 1; gHud = gCfg.iHud; if (gCfg.iVol < 0 || gCfg.iVol > 100) gCfg.iVol = 80; if (!gCfg.iSound) gCfg.iVol = 0; gVol = gCfg.iVol; gCfg.iSound = gVol > 0;
#ifdef E6
        gCfg.iDirect = 3;
#endif
        gCfg.iCheat[0] &= 3;
    }
    void SaveCfg() { TBuf<40> n; CfgName(n); RFile f; if (f.Replace(iCoeEnv->FsSession(), n, EFileWrite) == KErrNone) { f.Write(TPckgC<SCfg>(gCfg)); f.Close(); } }
    void PlayL()
    {
        iPage = EGame; Paint(); DrawNow(); iCoeEnv->WsSession().Flush(); TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion);
        if (gCfg.iDirect == 1) { gCfg.iDirect = 3; SaveCfg(); }                                              /* it was tried and the game did not live to tell */
        if (gCfg.iDirect != 3) {
            TInt x = 0, y = 1; HAL::Get(HALData::EDisplayXPixels, x); HAL::Get(HALData::EDisplayYPixels, y);                                                /* only where the display itself lies sideways */
            if (x > y) { gCfg.iDirect = 1; SaveCfg(); TRAPD(d, iDirect = CDirectScreenBitmap::NewL()); if (!d) d = iDirect->Create(TRect(Place(), iSize), CDirectScreenBitmap::EDoubleBuffer); if (d) { gUs[5] = d; delete iDirect; iDirect = 0; gCfg.iDirect = 3; SaveCfg(); } else iUpd = new (ELeave) CUpd; }
        }
        gUiId = RThread().Id(); User::LeaveIfError(gShown.CreateLocal(0)); User::LeaveIfError(gLock.CreateLocal()); User::LeaveIfError(gFileLock.CreateLocal()); iReady = new (ELeave) CReady(*this); iReady->Arm();
        TInt r = gGame.Create(_L("ctrgame"), Game, 0x10000, NULL, NULL); if (r) { rt_fmt(gMsg, "The game thread could not be created (%d).", (int)r); Message(); DrawNow(); return; } gGame.SetPriority(EPriorityLess); iOn = ETrue; gGame.Resume();
        if (gSnd.Create(_L("ctrsound"), SoundThread, 0x8000, 0x10000, 0x200000, NULL) == KErrNone) { gSndOn = 1; gSnd.SetPriority(EPriorityMore); gSnd.Resume(); }
    }
    void AbortNow(RDirectScreenAccess::TTerminationReasons) { iDsaOn = EFalse; }
    void Restart(RDirectScreenAccess::TTerminationReasons) { if (!iDsa) return; TRAPD(e, iDsa->StartL()); iDsaOn = e == KErrNone; }
    /* ---- launcher ---- */
    void Text(const TDesC &s, const CFont *f, TRgb c, const TRect &r, CGraphicsContext::TTextAlign a) { iGc->UseFont(f); iGc->SetPenStyle(CGraphicsContext::ESolidPen); iGc->SetPenColor(c); iGc->SetBrushStyle(CGraphicsContext::ENullBrush); iGc->DrawText(s, r, (r.Height() + f->AscentInPixels() - f->DescentInPixels()) / 2, a, 0); iGc->DiscardFont(); }
    void Box(const TRect &r, TRgb c) { iGc->SetPenStyle(CGraphicsContext::ENullPen); iGc->SetBrushStyle(CGraphicsContext::ESolidBrush); iGc->SetBrushColor(c); iGc->DrawRect(r); }
    void Message() { Box(TRect(iSize), KRgbBlack); TPtrC8 m((const TUint8 *)gMsg); TBuf<60> t; TInt y = 60, i = 0; const CFont *f = AknLayoutUtils::FontFromId(EAknLogicalFontPrimarySmallFont); while (i < m.Length()) { TInt n = Min(36, m.Length() - i); if (i + n < m.Length()) { TInt k = n; while (k > 0 && m[i + k] != ' ') k--; if (k) n = k + 1; } t.Copy(m.Mid(i, n)); Text(t, f, KRgbWhite, TRect(10, y, iSize.iWidth - 10, y + 24), CGraphicsContext::ELeft); y += 24; i += n; } }
    void LoadArt()                                          /* the pages' pictures, made by tools/art.py from the game's title screen */
    {
        for (TInt k = 0; k < 2; k++) {
            iArt[k] = new CFbsBitmap; if (!iArt[k]) continue; if (iArt[k]->Create(TSize(KArtW, KArtH), EColor64K)) { delete iArt[k]; iArt[k] = 0; continue; }
            TBuf<40> n; RFile f; TInt e = KErrNotFound; for (TInt d = 0; e && d < 4; d++) { n.Format(_L("%c:\\data\\ctr\\ui%d.bin"), "ecfg"[d], k); e = f.Open(iCoeEnv->FsSession(), n, EFileRead | EFileShareReadersOnly); }
            if (!e) { HBufC8 *h = HBufC8::New(KArtW * KArtH * 2); if (h) { TPtr8 q(h->Des()); e = f.Read(q); if (!e && q.Length() == KArtW * KArtH * 2) { iArt[k]->LockHeap(); Mem::Copy(iArt[k]->DataAddress(), q.Ptr(), KArtW * KArtH * 2); iArt[k]->UnlockHeap(); } else e = KErrCorrupt; delete h; } else e = KErrNoMemory; f.Close(); }
            if (e) { delete iArt[k]; iArt[k] = 0; }
        }
    }
    void Back(TInt k) { if (!iArt[k]) { Box(TRect(iSize), TRgb(10, 14, 40)); return; } if (iSize.iWidth != KArtW) iGc->DrawBitmap(TRect(iSize), iArt[k]); else iGc->BitBlt(TPoint(0, 0), iArt[k]); }
    void Glow(const TRect &r)                               /* the chosen line: red light that fades to the right, with a gold edge */
    {
        iBmp->LockHeap(); TUint16 *d = (TUint16 *)iBmp->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(iSize.iWidth, EColor64K) / 2, w = r.Width(), z = iBig ? 2 : 1;
        for (TInt y = r.iTl.iY; y < r.iBr.iY; y++) { TBool up = y * 2 < r.iTl.iY + r.iBr.iY; TInt cr = up ? 5 : 2, cg = up ? 20 : 11, cb = up ? 27 : 19; TUint16 *o = d + y * p + r.iTl.iX;
            for (TInt x = 0; x < w; x++) { TInt a = 30 + (w - x) * 226 / w; if (x < 3 * z) { o[x] = 0xFE60; continue; } TInt c = o[x], R = c >> 11, G = c >> 5 & 63, B = c & 31; R += (cr - R) * a >> 8; G += (cg - G) * a >> 8; B += (cb - B) * a >> 8; o[x] = (TUint16)(R << 11 | G << 5 | B); } }
        iBmp->UnlockHeap();
    }
    void Row(TInt x0, TInt y, TInt x1, const char *l, const TDesC &v, TBool sel, TRgb vc)
    {
        TInt z = iBig ? 2 : 1; TRect r(x0 * z, y * z, x1 * z, (y + 20) * z); if (sel) Glow(r); const CFont *f = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont); TBuf<40> t; t.Copy(TPtrC8((const TUint8 *)l)); TRect q(r.iTl.iX + 9 * z, r.iTl.iY, r.iBr.iX - 8 * z, r.iBr.iY);
        if (sel) Text(t, f, KRgbBlack, TRect(q.iTl + TPoint(z, z), q.Size()), CGraphicsContext::ELeft); Text(t, f, sel ? TRgb(255, 246, 226) : TRgb(214, 214, 224), q, CGraphicsContext::ELeft); if (v.Length()) Text(v, f, sel ? TRgb(255, 226, 150) : vc, q, CGraphicsContext::ERight);
    }
    void Row(TInt x0, TInt y, TInt x1, const char *l, const char *v, TBool sel, TRgb vc = TRgb(255, 200, 70)) { TBuf<30> t; t.Copy(TPtrC8((const TUint8 *)v)); Row(x0, y, x1, l, t, sel, vc); }
    void Paint()
    {
        const CFont *big = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont), *small = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont); TInt w = iSize.iWidth, h = iSize.iHeight, z = iBig ? 2 : 1, i; TBuf<40> n; TRgb lit(255, 226, 120), grey(190, 190, 200);
        if (iPage == EGame || iPage == EMain) {
            Back(0); if (iPage == EGame) { Text(_L("Loading..."), big, lit, TRect(152 * z, 110 * z, 314 * z, 150 * z), CGraphicsContext::ECenter); return; }
            char vol[16], ch[16]; TInt on = CheatsOn(); if (on) rt_fmt(ch, "%d ON", on); else rt_fmt(ch, "OFF"); if (gVol) rt_fmt(vol, "< %d%% >", gVol); else rt_fmt(vol, "< OFF >"); static const char *const l[8] = { "PLAY GAME", "Picture", "Auto Gas", "Volume", "FPS HUD", "Key Settings", "Cheats", "Exit" }; const char *v[8] = { "", KSize[gCfg.iSize].iN, gCfg.iAuto ? "ON" : "OFF", vol, gHud ? "ON" : "OFF", ">", ch, "" };
            for (i = 0; i < 8; i++) Row(152, 46 + i * 21, 314, l[i], v[i], i == iSel); Text(_L("v" VERSION "   port by Dafidz ID"), small, TRgb(150, 150, 165), TRect(140 * z, 220 * z, 312 * z, 238 * z), CGraphicsContext::ERight); return;
        }
        const TBool cheat = iPage == ECheats; Back(1); Text(cheat ? _L("Cheats") : _L("Key Settings"), big, lit, TRect(10 * z, 3 * z, w, 30 * z), CGraphicsContext::ELeft);
        const TInt vis = 8, items = cheat ? (TInt)KCheats : (TInt)KKeys, rows = items + 2; if (iSel < iTop) iTop = iSel; if (iSel >= iTop + vis) iTop = iSel - vis + 1;
        for (i = 0; i < vis && iTop + i < rows; i++) {
            TInt k = iTop + i; TBool s = k == iSel; if (cheat && k < KCheats) Row(10, 41 + i * 21, 303, KCheat[k].iN, k ? gCfg.iCheat[k] ? "ON" : "OFF" : KEndless[gCfg.iCheat[0]].iN, s); else if (k < items) { if (s && iGrab) n.Copy(_L("press a key...")); else KeyName(gCfg.iKey[k], n); Row(10, 41 + i * 21, 303, KAct[k].iName, n, s, TRgb(255, 200, 70)); } else Row(10, 41 + i * 21, 303, k == items ? cheat ? "All cheats off" : "Restore default keys" : "Back", "", s);
        }
        Box(TRect(307 * z, 42 * z, 309 * z, 208 * z), TRgb(26, 30, 60)); Box(TRect(307 * z, (42 + 166 * iTop / rows) * z, 309 * z, (42 + 166 * (iTop + vis) / rows) * z), TRgb(255, 190, 40));
        Text(iGrab ? _L("Press the new key") : cheat ? _L("They work from the next race on") : TPtrC(KHintKeys), small, iGrab ? lit : grey, TRect(0, 218 * z, w, 238 * z), CGraphicsContext::ECenter); (void)h;
    }
    CFbsBitmap *iBmp, *iBmp32, *iArt[2]; CFbsBitmap *iOwn, *iShow;
    CDirectScreenBitmap *iDirect; CUpd *iUpd;
    CRemConInterfaceSelector *iRem; CPeriodic *iRep; TInt iDir, iReps; u32 iVolT; TBool iVolOn, iFront;
    TInt iPics; TUint32 iSum[3]; CFbsBitmapDevice *iDev; CFbsBitGc *iGc; CDirectScreenAccess *iDsa; CReady *iReady;  TSize iSize; TBool iBig, iOn, iDsaOn, iGrab; TPage iPage; TInt iSel, iTop, iCount;
};

class CUi : public CAknAppUi
{
public:
    void ConstructL() { BaseConstructL(EAknEnableSkin); SetOrientationL(EAppUiOrientationLandscape); iView = new (ELeave) CView; iView->ConstructL(); AddToStackL(iView); }
    ~CUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
    void HandleCommandL(TInt c) { if (c == EEikCmdExit || c == EAknSoftkeyExit) Exit(); }
    void HandleForegroundEventL(TBool f) { CAknAppUi::HandleForegroundEventL(f); if (iView) iView->Front(f); }
private: CView *iView;
};
class CDoc : public CAknDocument { public: CDoc(CEikApplication &a) : CAknDocument(a) {} CEikAppUi *CreateAppUiL() { return new (ELeave) CUi; } };
class CApp : public CAknApplication { TUid AppDllUid() const { return KUidCtr; } CApaDocument *CreateDocumentL() { return new (ELeave) CDoc(*this); } };
static CApaApplication *NewApp() { return new CApp; }
TInt E32Main() { return EikStart::RunApplication(NewApp); }
