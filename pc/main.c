// Test program: runs without a window. ctrpc <data dir> <script> <out dir>
// script lines:  <vblank> <buttons hex> hold   |   <vblank> shot <name>   |   <vblank> end
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/plat_api.h"
static struct { int t; unsigned b; char shot[32]; int end; } ev[512]; static int nev, cur; static unsigned btn; static unsigned long long now, real0; static const char *out; static char want[32];
static unsigned long long rt(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }
#define frames g_pics
int frames;
unsigned long long plat_us(void) { return now; }
void plat_log(const char *s) { fputs(s, stdout); fflush(stdout); }
int plat_quit(void) { return 0; }
void snd_orig(short *, int); static FILE *wav; static long wn; void snd_lock(void) {} void snd_unlock(void) {} void plat_snd_wait(void) {} static int ft;
static void sound(void) { static short b[64 * 16]; while ((unsigned long long)wn * 1000000 / 22050 < now) { if (getenv("ORIG")) snd_orig(b, 512); else snd_render(b, 512); if (wav) fwrite(b, 4, 512, wav); wn += 512; } }
static void step(void) { sound(); int vb = (int)(now / 16718);
	while (cur < nev && ev[cur].t <= vb) { if (ev[cur].end) { printf("end: %d pictures, %.1f s real\n", frames, (rt() - real0) / 1e6); fflush(stdout); if (wav) fclose(wav); exit(0); } if (ev[cur].shot[0]) strcpy(want, ev[cur].shot); else btn = ev[cur].b; cur++; } }
void plat_sleep_us(unsigned us) { now += us; step(); }
unsigned plat_buttons(void) { return btn; }
void plat_present(const unsigned short *p, int w, int h, int st) { frames++; now += 1000 + ft; step(); 
	if (want[0]) { char n[256]; FILE *f; int x, y; snprintf(n, sizeof n, "%s/%s.ppm", out, want); f = fopen(n, "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h);
		for (y = 0; y < h; y++) for (x = 0; x < w; x++) { unsigned c = p[y * st + x]; fputc((c & 31) << 3, f); fputc(((c >> 5) & 31) << 3, f); fputc(((c >> 10) & 31) << 3, f); }
		fclose(f); printf("shot %s at vb %d\n", want, (int)(now / 16718)); want[0] = 0; } }
extern int g_testBot, g_noxa, g_testLevel, g_testMode;
void xa_test(const char *, int, int, int);
int main(int c, char **v) { if (c == 2) { char b[200]; sprintf(b, "%s/assets/XA/MUSIC/S00.XA", v[1]); xa_test(b, 0, 8, 1); xa_test(b, 3, 8, 1); sprintf(b, "%s/assets/XA/ENG/GAME/S00.XA", v[1]); xa_test(b, 5, 16, 0); return 0; }
 char l[128]; FILE *f; if (c < 4) return 1; out = v[3]; f = fopen(v[2], "r"); if (!f) return 2;
	if (getenv("W")) g_optW = atoi(getenv("W")); if (getenv("H")) g_optH = atoi(getenv("H"));
	while (fgets(l, sizeof l, f)) { char a[32] = "", b[32] = ""; int t; if (sscanf(l, "%d %31s %31s", &t, a, b) < 2) continue; ev[nev].t = t; if (!strcmp(a, "shot")) strcpy(ev[nev].shot, b); else if (!strcmp(a, "end")) ev[nev].end = 1; else ev[nev].b = strtoul(a, 0, 16); nev++; }
	if (getenv("BOT")) g_testBot = atoi(getenv("BOT")); g_optAuto = getenv("AUTO") != 0; if (getenv("CHEAT")) g_optCheat = strtol(getenv("CHEAT"), 0, 16); if (getenv("UNLOCK")) g_optUnlock = atoi(getenv("UNLOCK")); g_noxa = getenv("NOXA") != 0; if (getenv("FT")) ft = atoi(getenv("FT")); if (getenv("WAV")) wav = fopen(getenv("WAV"), "wb");
	if (getenv("LEV")) g_testLevel = atoi(getenv("LEV")); if (getenv("MODE")) g_testMode = strtol(getenv("MODE"), 0, 16); real0 = rt(); return ctr_run(v[1]); }
