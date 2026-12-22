// Clock, pad, log and start-up
#include "plat_api.h"
int CTR_Main(void); void initTables(void);
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
static void logv(const char *pre, const char *fmt, va_list a) { char b[512]; int n = snprintf(b, sizeof b, "%s", pre); vsnprintf(b + n, sizeof b - n, fmt, a); plat_log(b); }
void Platform_Log(const char *f, ...) { va_list a; va_start(a, f); logv("", f, a); va_end(a); }
void Platform_LogWarn(const char *f, ...) { va_list a; va_start(a, f); logv("", f, a); va_end(a); }
void Platform_LogError(const char *f, ...) { va_list a; va_start(a, f); logv("ERROR ", f, a); va_end(a); }
void Platform_LogFlush(void) {}
int (*GPU_printf)(const char *, ...) = printf;

// pad: two slots, only the first is connected (digital pad)
static u8 *s_pad[2];
int g_optAuto; int game_racing(void);
extern unsigned g_macroPad;
static void padWrite(void) { unsigned b = plat_buttons(); if (g_macroPad) b = (b & ~(PAD_LEFT | PAD_RIGHT | PAD_L1 | PAD_R1)) | g_macroPad; if (g_optAuto && !(b & (PAD_SQR | PAD_X)) && game_racing()) b |= PAD_X; b = ~b;
	if (s_pad[0]) { s_pad[0][0] = 0; s_pad[0][1] = 0x41; s_pad[0][2] = b; s_pad[0][3] = b >> 8; s_pad[0][4] = s_pad[0][5] = s_pad[0][6] = s_pad[0][7] = 128; }
	if (s_pad[1]) { s_pad[1][0] = 0xff; s_pad[1][1] = 0; s_pad[1][2] = s_pad[1][3] = 0xff; } }
void Platform_InputPadInit(int slot, unsigned char *p) { if (slot >= 0 && slot < 2) s_pad[slot] = p; padWrite(); }
int Platform_InputPadGetState(int port) { return port == 0 ? PadStateStable : PadStateDiscon; }
void Platform_InputPadVibrate(int p, unsigned char *t, int n) { (void)p; (void)t; (void)n; }
int Platform_PollInput(void) { if (g_padCommEnable) padWrite(); return 1; }
void Platform_PollHostEvents(void) {}
int NikoGetEnterKey(void) { return 0; }

// vertical blanks: 59.817 Hz
#define VB_NS 16718
static u64 s_next; static int s_vb;
static int s_inVb, s_seen;
static void emitVb(void) { s_inVb = 1; NativeRCnt_EmitVBlank(); if (vsync_callback) vsync_callback(); NativeAudio_StepVBlank(); s_vb++; s_inVb = 0; }
static void catchUp(void) { u64 n = plat_us(); int k = 0; if (!s_next) s_next = n + VB_NS;
	if (n > s_next + 8 * VB_NS) { emitVb(); s_next = n + VB_NS; return; }
	while (plat_us() >= s_next && k++ < 8) { emitVb(); s_next += VB_NS; } }
static void waitVb(void) { u64 n; if (!s_next) s_next = plat_us() + VB_NS;
	while ((n = plat_us()) < s_next) plat_sleep_us((unsigned)(s_next - n));
	emitVb(); s_next += VB_NS; }
// the counter behind the game's clock goes on between the blanks, so that a picture's duration is its real one
int GetRCnt(int spec) { int c = orig_GetRCnt(spec); if (!s_inVb && s_next) { s64 t = (s64)(plat_us() + VB_NS - s_next); int f = t <= 0 ? 0 : t >= VB_NS ? 262 : (int)t * 263 / VB_NS; c += f > 262 ? 262 : f; } return c; }
// VSync(0) returns at once when a blank has passed since the last call: a late picture does not wait for the next one
int VSync(int mode) { int i; if (mode < 0) return s_vb;
	catchUp(); if (mode) for (i = 0; i < mode; i++) waitVb(); else if (s_vb == s_seen) waitVb(); s_seen = s_vb;
	if (plat_quit()) exit(0);
	return s_vb; }
int Platform_GetVBlankCount(void) { return s_vb; }
void Platform_WaitUntilVBlank(int t) { if (t <= s_vb) return; catchUp(); while (s_vb < t) waitVb(); }

s32 NativePlatform_PathExists(const char *p) { struct stat s; return p && *p && stat(p, &s) == 0; }
s32 NativePlatform_FileExists(const char *p) { struct stat s; return p && *p && stat(p, &s) == 0 && S_ISREG(s.st_mode); }
s32 NativePlatform_DirectoryExists(const char *p) { struct stat s; return p && *p && stat(p, &s) == 0 && S_ISDIR(s.st_mode); }
s32 NativePlatform_MakeDir(const char *p) { return mkdir(p, 0777) == 0 || NativePlatform_PathExists(p); }
s32 NativePlatform_CreateDirs(const char *p) { return NativePlatform_MakeDir(p); }

int ctr_run(const char *dir) {
	char b[300]; snprintf(b, sizeof b, "%s/", dir);
	if (!NativeAssets_Init(b)) { plat_log("asset folder not set\n"); return 1; }
	if (!NativeAssets_Validate()) { plat_log("game files missing\n"); return 2; }
	snprintf(b, sizeof b, "%s/memcards", dir); NativeMemcard_SetRoot(b);      // the phone has no current folder: a relative name cannot be opened there
	initTables(); Platform_InitScratchpad(); Platform_RepairResidentPointers(0);
	return CTR_Main();
}
