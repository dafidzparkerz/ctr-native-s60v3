// The PS1 graphics chip in software. Whole numbers only.
// VRAM keeps its original 1024x512 layout for textures. The two picture pages (x < 512, y 0.. and 296..) are drawn in
// buffers of their own (g_optW wide, g_optH high), so the 512x216 picture never has to be drawn at full width.
#include <psx/libgte.h>
#include <psx/libgpu.h>
#include <psx/libetc.h>
#include "plat_api.h"

#define VW 1024
#define VH 512
#define PAGEH 216
#define PAGE1 0x128
#define FBMAXW 512
#define FBMAXH 240
#define CIN static inline __attribute__((always_inline))
#define NOIN static __attribute__((noinline))

int g_optW = 320, g_optH = 216;
static u16 s_vram[VW * VH + 2048];
// The same texels for reading, one block of 128 bytes x 256 lines for every 64 words of VRAM. In VRAM itself the lines of a texture are 2048 bytes
// apart, so that a 16 KB cache with 4 ways holds only 8 of them. Every write to s_vram is repeated here (texSync).
static u8 s_tex[33 * 32768] __attribute__((aligned(32)));
static int s_offDrawn;                       // something was drawn into VRAM itself, not yet in s_tex
static u16 s_fb[2][FBMAXW * FBMAXH];
static u16 s_view[FBMAXW * FBMAXH];
static int s_lastPage;
static u8 s_pageStale[2];                    // 1: the VRAM copy of the page is older than the page

DISPENV activeDispEnv; DRAWENV activeDrawEnv;
int g_GPUDisabledState, g_dbg_emulatorPaused;
void (*drawsync_callback)(void);
struct GpuStats { unsigned tris, rects, px, texpx, semipx, gpx, spans, skipped; } g_gs;

// ---- target ------------------------------------------------------------------------------------------------------
static struct { u16 *base; int stride, x0, y0, x1, y1;       // clip in target pixels, x1/y1 exclusive
	int sx, sy, bx, by, on, page, ofx, ofy; } T;          // screen position (1/16 px) = (v * sx >> 12) + bx
static struct { const u8 *tex; const u16 *clut; int mode, uand, uor, vand, vor, win; } X;
static int s_dirtyEnv = 1; int s_skipDraw;
static u16 s_clutMod[256];

static int pageOf(int x, int y, int w, int h) {
	if (x < 0 || x + w > 512 || y < 0) return -1;
	if (y + h <= PAGEH + 24 && y < PAGEH) return 0;
	if (y >= PAGE1 && y + h <= 512) return 1;
	return -1;
}
static void setupTarget(void) {
	const RECT16 *c = &activeDrawEnv.clip; int p = pageOf(c->x, c->y, c->w, c->h);
	s_dirtyEnv = 0; T.page = p; T.ofx = activeDrawEnv.ofs[0]; T.ofy = activeDrawEnv.ofs[1];
	if (p >= 0) {
		int py = p ? PAGE1 : 0; T.on = 1; T.base = s_fb[p]; T.stride = FBMAXW;
		T.sx = g_optW * 65536 / 512; T.sy = g_optH * 65536 / PAGEH;
		T.x0 = (c->x * g_optW + 511) / 512; T.x1 = ((c->x + c->w) * g_optW + 511) / 512;
		T.y0 = ((c->y - py) * g_optH + PAGEH - 1) / PAGEH; T.y1 = ((c->y - py + c->h) * g_optH + PAGEH - 1) / PAGEH;
		if (T.y1 > g_optH) T.y1 = g_optH;
		if (T.x1 > g_optW) T.x1 = g_optW;
		T.ofy -= py; T.bx = -((512 * 16 / g_optW - 16) * g_optW / 1024); T.by = -((PAGEH * 16 / g_optH - 16) * g_optH / PAGEH / 2);
		if (T.by > 0) T.by = 0;
	} else {
		T.on = 0; T.base = s_vram; T.stride = VW; T.sx = T.sy = 65536; T.bx = T.by = 0;
		T.x0 = c->x < 0 ? 0 : c->x; T.y0 = c->y < 0 ? 0 : c->y; T.x1 = c->x + c->w; T.y1 = c->y + c->h;
		if (T.x1 > VW) T.x1 = VW;
		if (T.y1 > VH) T.y1 = VH;
	}
	X.win = (activeDrawEnv.tw.w | activeDrawEnv.tw.h) != 0;
	X.uand = ~(activeDrawEnv.tw.w * 8) & 255; X.uor = (activeDrawEnv.tw.x & activeDrawEnv.tw.w) * 8;
	X.vand = ~(activeDrawEnv.tw.h * 8) & 255; X.vor = (activeDrawEnv.tw.y & activeDrawEnv.tw.h) * 8;
}
CIN int tx(int x) { return ((x * T.sx) >> 12) + T.bx; }
CIN int ty(int y) { return ((y * T.sy) >> 12) + T.by; }

static void texSync(int x, int y, int w, int h) {
	int j; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > VW) w = VW - x; if (y + h > VH) h = VH - y;
	while (w > 0) { int k = 64 - (x & 63); if (k > w) k = w;
		for (j = y; j < y + h; j++) memcpy(s_tex + ((j >> 8) * 16 + (x >> 6)) * 32768 + (j & 255) * 128 + (x & 63) * 2, s_vram + j * VW + x, k * 2);
		x += k; w -= k; } }
// ---- copies between the pages and VRAM -----------------------------------------------------------------------------
static void pageToVram(int p, int x, int y, int w, int h) {        // y inside the page
	int i, j, st = g_optW * 65536 / 512; u16 *d;
	if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
	if (x + w > 512) w = 512 - x;
	if (y + h > PAGEH) h = PAGEH - y;
	for (j = 0; j < h; j++) { const u16 *s = s_fb[p] + (y + j) * g_optH / PAGEH * FBMAXW; d = s_vram + ((p ? PAGE1 : 0) + y + j) * VW + x;
		for (i = 0; i < w; i++) d[i] = s[((x + i) * st) >> 16]; }
	if (w > 0 && h > 0) texSync(x, (p ? PAGE1 : 0) + y, w, h);
}
static void vramToPage(int p, int x, int y, int w, int h) {
	int i, j, x0, x1, y0, y1, st = 512 * 65536 / g_optW, py = p ? PAGE1 : 0;
	if (y + h > PAGEH) h = PAGEH - y;
	if (x + w > 512) w = 512 - x;
	if (x < 0 || y < 0 || w <= 0 || h <= 0) return;
	x0 = x * g_optW / 512; x1 = ((x + w) * g_optW + 511) / 512; y0 = y * g_optH / PAGEH; y1 = ((y + h) * g_optH + PAGEH - 1) / PAGEH;
	for (j = y0; j < y1 && j < g_optH; j++) { const u16 *s = s_vram + (py + j * PAGEH / g_optH) * VW; u16 *d = s_fb[p] + j * FBMAXW;
		for (i = x0; i < x1; i++) d[i] = s[(i * st) >> 16]; }
}
static void needVram(int x, int y, int w, int h) {                  // somebody reads this part of VRAM
	int p; for (p = 0; p < 2; p++) { int py = p ? PAGE1 : 0;
		if (s_pageStale[p] && x < 512 && y < py + PAGEH && y + h > py) pageToVram(p, x, y - py, w, h); }
}
static void vramChanged(int x, int y, int w, int h) {
	int p; for (p = 0; p < 2; p++) { int py = p ? PAGE1 : 0, a = y, b = y + h;
		if (x >= 512 || a >= py + PAGEH || b <= py) continue;
		if (a < py) a = py;
		vramToPage(p, x, a - py, w, b - a); }
}

// ---- colour arithmetic ---------------------------------------------------------------------------------------------
CIN u32 addSat(u32 b, u32 f) {
	u32 t = (b & 0x7c1f) + (f & 0x7c1f), g = (b & 0x3e0) + (f & 0x3e0), m = t & 0x8020; t |= m - (m >> 5); m = g & 0x400; g |= m - (m >> 5);
	return (t & 0x7c1f) | (g & 0x3e0);
}
CIN u32 blend(int k, u32 b, u32 f) {
	if (k == 0) return ((b & 0x7bde) >> 1) + ((f & 0x7bde) >> 1);
	if (k == 1) return addSat(b, f);
	if (k == 3) return addSat(b, (f >> 2) & 0x1ce7);
	{ u32 t = ((b & 0x7c1f) | 0x8020) - (f & 0x7c1f), g = ((b & 0x3e0) | 0x400) - (f & 0x3e0), m = t & 0x8020; t &= m - (m >> 5); m = g & 0x400; g &= m - (m >> 5);
	  return (t & 0x7c1f) | (g & 0x3e0); }
}
CIN u32 sat5(u32 v) { return v > 31 ? 31 : v; }
CIN u32 modc(u32 c, u32 r, u32 g, u32 b) {                            // r,g,b 0..255, 128 = unchanged
	return sat5(((c & 31) * r) >> 7) | sat5((((c >> 5) & 31) * g) >> 7) << 5 | sat5((((c >> 10) & 31) * b) >> 7) << 10 | (c & 0x8000);
}

// ---- spans ---------------------------------------------------------------------------------------------------------
// TM 0 none 1: 4 bit 2: 8 bit 3: 15 bit; GS gouraud; SM -1 opaque else blend mode
typedef struct { int u, v, r, g, b, du, dv, dr, dg, db; } Grad;
typedef void (*SpanFn)(u16 *d, int n, const Grad *g, u32 flat);
CIN u32 texel(int tm, const u8 *t, const u16 *cl, u32 u, u32 v) {     // u,v 16.16
	u32 o = (v >> 9) & (255 << 7);
	if (tm == 1) { u32 b = t[o + ((u >> 17) & 127)]; return cl[(b >> ((u >> 14) & 4)) & 15]; }
	if (tm == 2) return cl[t[o + ((u >> 16) & 127) + ((u >> 8) & 32768)]];
	return *(const u16 *)(t + o + ((u >> 15) & 126) + ((u >> 7) & (3 << 15)));
}
CIN void span(u16 *d, int n, const Grad *G, u32 flat, int tm, int gs, int sm, int win) {
	int u = G->u, v = G->v, du = G->du, dv = G->dv, r = G->r, g = G->g, b = G->b, dr = G->dr, dg = G->dg, db = G->db;
	const u8 *t = X.tex; const u16 *cl = X.clut; u16 *e = d + n;
	do {
		u32 c;
		if (tm) {
			u32 uu = u, vv = v;
			if (win) { uu = ((((u >> 16) & X.uand) | X.uor) << 16) | (u & 0xffff); vv = (((v >> 16) & X.vand) | X.vor) << 16; }
			c = texel(tm, t, cl, uu, vv); u += du; v += dv;
			if (c) {
				if (gs) c = modc(c, (u32)r >> 16, (u32)g >> 16, (u32)b >> 16);
				if (sm >= 0 && (c & 0x8000)) c = blend(sm, *d, c) | 0x8000;
				*d = c;
			}
		} else {
			c = gs ? ((u32)r >> 19) | ((u32)g >> 19) << 5 | ((u32)b >> 19) << 10 : flat;
			if (sm >= 0) c = blend(sm, *d, c);
			*d = c;
		}
		if (gs) { r += dr; g += dg; b += db; }
	} while (++d < e);
}
#define F(tm, gs, sm, nm) static void sp_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 0); } \
	static void sw_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 1); }
#define F5(tm, gs) F(tm, gs, -1, o) F(tm, gs, 0, a) F(tm, gs, 1, b) F(tm, gs, 2, c) F(tm, gs, 3, d)
F5(0,0) F5(0,1) F5(1,0) F5(1,1) F5(2,0) F5(2,1) F5(3,0) F5(3,1)
#define R5(p, tm, gs) { p##_##tm##gs##o, p##_##tm##gs##a, p##_##tm##gs##b, p##_##tm##gs##c, p##_##tm##gs##d }
static const SpanFn s_spans[2][4][2][5] = {
	{ { R5(sp,0,0), R5(sp,0,1) }, { R5(sp,1,0), R5(sp,1,1) }, { R5(sp,2,0), R5(sp,2,1) }, { R5(sp,3,0), R5(sp,3,1) } },
	{ { R5(sp,0,0), R5(sp,0,1) }, { R5(sw,1,0), R5(sw,1,1) }, { R5(sw,2,0), R5(sw,2,1) }, { R5(sw,3,0), R5(sw,3,1) } } };

// ---- fast rows: 4 bit texture on a picture page, no texture window ---------------------------------------------------
// uv: v 8.8 high, u 8.8 low; rb: b 8.7 high, r 8.7 low; g 8.7. Colour steps never leave 0..255 inside a triangle (+ a margin, see tri).
typedef struct { int xl, xr, dl, dr, n; u16 *row; int u, v, du, dv, uy, vy, r, g, b, dr_, dg_, db_, ry, gy, by; } Rows;
typedef void (*RowFn)(Rows *w);
#if defined(__arm__)
CIN u32 us5(int v) { u32 r; __asm__("usat %0, #5, %1, asr #14" : "=r"(r) : "r"(v)); return r; }
#else
CIN u32 us5(int v) { v >>= 14; return v < 0 ? 0 : v > 31 ? 31 : v; }
#endif
CIN void rows(Rows *w, int gs, int sm) {
	const u8 *tex = X.tex; const u16 *cl = X.clut; int xl = w->xl, xr = w->xr, n = w->n, cx0 = T.x0, cx1 = T.x1; u16 *row = w->row;
	int U = w->u, V = w->v, R = w->r, Gc = w->g, B = w->b; u32 duv = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8), drb = ((u32)(w->db_ >> 9) << 16) + (u32)(w->dr_ >> 9); int dg = w->dg_ >> 9;
	do {
		int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
		if (p0 < cx0) p0 = cx0;
		if (p1 > cx1) p1 = cx1;
		while (p0 < p1) {
			u16 *d = row + p0, *e; int k = p1 - p0; u32 uv, rb = 0; int g = 0;
			if (k > 64) k = 64;                                // start values are exact again every 64 pixels
			e = d + k; uv = ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff);
			if (gs) { rb = ((u32)((B + p0 * w->db_) >> 9) << 16) + ((u32)((R + p0 * w->dr_) >> 9) & 0xffff); g = (Gc + p0 * w->dg_) >> 9; }
			p0 += k; g_gs.px += k;
			do {
				u32 c = tex[((uv >> 17) & (255 << 7)) + ((uv >> 9) & 127)]; if (uv & 0x100) c >>= 4;
				c = cl[c & 15]; uv += duv;
				if (c) {
					u32 q = c;
					if (gs) q = us5((int)(s16)(c & 31) * (s16)rb) | us5((int)(s16)((c >> 5) & 31) * (s16)g) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16)) << 10;
					if (sm >= 0 && (c & 0x8000)) q = blend(sm, *d, q);
					*d = q;
				}
				if (gs) { rb += drb; g += dg; }
			} while (++d < e);
		}
		xl += w->dl; xr += w->dr; row += FBMAXW; U += w->uy; V += w->vy; if (gs) { R += w->ry; Gc += w->gy; B += w->by; }
	} while (--n);
}
#define RF(gs, sm, nm) static void rw_##gs##nm(Rows *w) { rows(w, gs, sm); }
RF(0,-1,o) RF(0,0,a) RF(0,1,b) RF(0,2,c) RF(0,3,d) RF(1,-1,o) RF(1,0,a) RF(1,1,b) RF(1,2,c) RF(1,3,d)
static const RowFn s_rows[2][5] = { { rw_0o, rw_0a, rw_0b, rw_0c, rw_0d }, { rw_1o, rw_1a, rw_1b, rw_1c, rw_1d } };
static RowFn s_rowFn;

// ---- small opaque triangles (most of them): at most 64 x 64 pixels and inside the clip, everything stepped in packed form ------------------------
// uv as in Rows, relative to column 0 of the box; gg: green 8.7 high, pixels left low (its step also counts down). xl, xr: 16.16 + 0xffff from the box' left.
typedef struct { int xl, xr; u32 uv, rb, gg; u16 *row; int dl, dr; u32 uvy, rby, ggy; int stride; u32 duv, drb, dgg; const u8 *tex; const u16 *clut; int n; } Box;
void box_0(Box *w); void box_1(Box *w);
typedef void (*BoxFn)(Box *w); static BoxFn s_boxFn;
#if defined(__arm__)
#define BOXROW " ldmia r0, {r1-r6}\n add r7, r0, #24\n ldmia r7, {r7-r12}\n"           /* xl xr uv rb gg row + their steps */ \
	" add r7, r1, r7\n add r8, r2, r8\n add r9, r3, r9\n add r10, r4, r10\n add r11, r5, r11\n add r12, r6, r12\n stmia r0, {r7-r12}\n mov r10, r1, asr #16\n mov r11, r2, asr #16\n cmp r10, r11\n bge 8f\n"
#define BOXEND "8: ldr r1, [r0, #68]\n subs r1, r1, #1\n str r1, [r0, #68]\n bne 1b\n ldmfd sp!, {r4-r11, pc}\n"
#define TX(uv, a, b) " uxtb " a ", " uv ", ror #8\n mov " b ", " uv ", lsr #24\n movs " a ", " a ", lsr #1\n add " b ", r8, " b ", lsl #7\n ldrb " b ", [" b ", " a "]\n"
__asm__(".text\n.arm\n.align 5\n.global box_1\n.type box_1,%function\nbox_1:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n add r12, r0, #48\n mov r2, r3\n mov r3, r4\n add r4, r5, r11\n mov lr, r10\n ldmia r12, {r5-r9}\n"            /* r1 dst r2 uv r3 rb r4 gg r5 duv r6 drb r7 dgg r8 texels r9 palette */
" mla r2, lr, r5, r2\n mla r3, lr, r6, r3\n mla r4, lr, r7, r4\n"
"2:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n add r1, r1, #2\n cmp r11, #0\n beq 3f\n"
" and r10, r11, #0x1f\n and r12, r11, #0x3e0\n smulbb r10, r10, r3\n and lr, r11, #0x7c00\n smulbt r12, r12, r4\n smulbt lr, lr, r3\n usat r10, #5, r10, asr #14\n usat r12, #5, r12, asr #19\n usat lr, #5, lr, asr #24\n orr r10, r10, r12, lsl #5\n orr r10, r10, lr, lsl #10\n strh r10, [r1, #-2]\n"
"3: add r4, r4, r7\n add r3, r3, r6\n movs r10, r4, lsl #16\n bne 2b\n" BOXEND
".align 5\n.global box_0\n.type box_0,%function\nbox_0:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n mov lr, r10\n sub r6, r11, r10\n ldr r5, [r0, #48]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n mla r2, lr, r5, r3\n"           /* r6 pixels left */
" tst r6, #1\n beq 4f\n" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n sub r6, r6, #1\n cmp r11, #0\n strhne r11, [r1]\n add r1, r1, #2\n"
"4: subs r6, r6, #2\n bmi 8f\n"
"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n"
" cmp r11, #0\n strhne r11, [r1]\n cmp r12, #0\n strhne r12, [r1, #2]\n add r1, r1, #4\n subs r6, r6, #2\n bpl 5b\n" BOXEND);
#else
CIN void boxc(Box *w, int gs) { int i; do { int p0 = w->xl >> 16, p1 = w->xr >> 16; u32 uv = w->uv + p0 * w->duv, rb = w->rb + p0 * w->drb, gg = w->gg + p0 * w->dgg;
		for (i = p0; i < p1; i++, uv += w->duv, rb += w->drb, gg += w->dgg) { u32 c = w->tex[(uv >> 24) * 128 + ((uv >> 9) & 127)]; c = w->clut[uv & 0x100 ? c >> 4 : c & 15]; if (!c) continue;
			if (gs) c = us5((int)(s16)(c & 31) * (s16)rb) | us5((int)(s16)((c >> 5) & 31) * (s16)(gg >> 16)) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16)) << 10; w->row[i] = c; }
		w->xl += w->dl; w->xr += w->dr; w->uv += w->uvy; w->rb += w->rby; w->gg += w->ggy; w->row = (u16 *)((char *)w->row + w->stride); } while (--w->n); }
void box_0(Box *w) { boxc(w, 0); } void box_1(Box *w) { boxc(w, 1); }
#endif

// ---- reciprocals: rcp(n) ~ 2^30 / n for 1 <= n < 2^31, as mantissa and shift ------------------------------------------
static u32 s_rcp[1025];                                             // 2^30/(1024+i) << 0
static u32 s_rcpy[8193];                                            // 2^28 / n (dy in 1/16)
static u16 s_mod5[1];
void initTables(void) { int i; for (i = 0; i <= 1024; i++) s_rcp[i] = (1u << 31) / (1024 + i);
	for (i = 1; i <= 8192; i++) s_rcpy[i] = (1u << 28) / i; (void)s_mod5; }

typedef struct { int x, y, u, v; u32 c; } Vtx;

static u32 flat15(u32 c) { return ((c >> 3) & 31) | ((c >> 11) & 31) << 5 | ((c >> 19) & 31) << 10; }

static void setTexture(int tpage, int clut) {
	static u32 s_last = ~0u; int px = (tpage & 15) * 64, py = (tpage & 16) ? 256 : 0, cx = (clut & 0x3f) * 16, cy = (clut >> 6) & 511; (void)s_last; if (s_offDrawn) { s_offDrawn = 0; texSync(0, 0, VW, VH); }
	X.mode = (tpage >> 7) & 3; if (X.mode == 3) X.mode = 2;
	X.mode++; X.tex = s_tex + (py / 16 + (tpage & 15)) * 32768; X.clut = s_vram + cy * VW + cx;
}
// textured prims that read from a picture page (heat waves and the like)
static void feedback(int tpage, const Vtx *v, int n) {
	int px = (tpage & 15) * 64, py = (tpage & 16) ? 256 : 0, u0 = 255, u1 = 0, v0 = 255, v1 = 0, i, sh = X.mode == 1 ? 2 : X.mode == 2 ? 1 : 0;
	if (px >= 512) return;
	if (py == 0 ? !s_pageStale[0] && !s_pageStale[1] : !s_pageStale[1]) return;
	for (i = 0; i < n; i++) { if (v[i].u < u0) u0 = v[i].u; if (v[i].u > u1) u1 = v[i].u; if (v[i].v < v0) v0 = v[i].v; if (v[i].v > v1) v1 = v[i].v; }
	needVram(px + (u0 >> sh), py + v0, ((u1 - u0) >> sh) + 2, v1 - v0 + 1);
}

// colour * texture for one colour over the whole surface: change the palette instead of every pixel
static u32 s_modKey, s_modClut; static int s_modN;
static void modPalette(u32 col) {
	int i, n = X.mode == 1 ? 16 : 256; const u16 *s = X.clut; u32 r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
	for (i = 0; i < n; i++) { u32 c = s[i]; if (c) { c = modc(c, r, g, b); if (!c) c = 1 << 10; } s_clutMod[i] = c; }
	X.clut = s_clutMod; (void)s_modKey; (void)s_modClut; (void)s_modN;
}

CIN int gradOf(int num, u32 rc, int z) { s64 p = (s64)num * (int)rc; return (int)((u32)(p >> 32) << z | (u32)p >> (32 - z)); }          // (num * rc) >> (32 - z), z 1..31

static void tri(const Vtx *a, const Vtx *b, const Vtx *c, SpanFn fn, int tex, int gs, u32 flat) {
	const Vtx *t; int area, y, yb, yc, i; int xl, xr, dl, dr, x02, d02, d; u16 *row; Grad G, L; int neg = 0;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	y = (a->y + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0;
	if (yc > T.y1) yc = T.y1;
	if (y >= yc) return;
	{ int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	  if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return; }
	area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);      // > 0: b is right of a-c
	if (!area) return;
	g_gs.tris++;
	if (tex || gs) {
		u32 aa = area < 0 ? -area : area; int z = __builtin_clz(aa), sh; u32 rc; int x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y;
		// 1/aa = s_rcp[mant] / 2^(31 + 21 - z) ; mant = top 11 bits
		u32 m = aa << z; rc = s_rcp[(m >> 21) - 1024]; { u32 lo = (m >> 11) & 1023, r2 = s_rcp[(m >> 21) - 1023]; rc -= ((rc - r2) * lo) >> 10; }
		sh = z; (void)neg;                                       // result 16.16 per pixel (num is in 1/16 px)
		if (area < 0) { x1 = -x1; y1 = -y1; x2 = -x2; y2 = -y2; }
#define GR(f, dxn, dyn, v0, v1, v2) { int e1 = (v1) - (v0), e2 = (v2) - (v0); L.dxn = gradOf(e1 * y2 - e2 * y1, rc, sh); L.dyn = gradOf(e2 * x1 - e1 * x2, rc, sh); }
		int gxu = 0, gyu = 0;
		(void)gxu; (void)gyu;
		if (tex) { GR(u, du, u, a->u, b->u, c->u); GR(v, dv, v, a->v, b->v, c->v); }
		if (gs) { GR(r, dr, r, a->c & 255, b->c & 255, c->c & 255); GR(g, dg, g, (a->c >> 8) & 255, (b->c >> 8) & 255, (c->c >> 8) & 255);
			GR(b, db, b, (a->c >> 16) & 255, (b->c >> 16) & 255, (c->c >> 16) & 255); }
	}
	// L.u .. L.b hold d/dy for now; value at pixel (px,py) = v0 + (px*16-ax)*dx/16 + (py*16-ay)*dy/16
#define V0(f, dxn, val) (((val) << 16) + 0x8000 - (int)(((s64)a->x * L.dxn + (s64)a->y * L.f) >> 4))
	{ int bu = tex ? V0(u, du, a->u) : 0, bv = tex ? V0(v, dv, a->v) : 0, br = 0, bg = 0, bb = 0; if (gs) { br = V0(r, dr, a->c & 255); bg = V0(g, dg, (a->c >> 8) & 255); bb = V0(b, db, (a->c >> 16) & 255); }
	int lim = 0xff0000, box = 0, bx = 0; Box k;
	if (!s_rowFn) G = L;
	if (s_boxFn && yc - y <= 64) { int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x; bx = mn >> 4; box = mx - mn <= 63 * 16 && mn >= T.x0 * 16 + 16 && mx <= T.x1 * 16; }
	if (box) {
#define PK(hi, lo, s) (((u32)(((hi) + (1 << (s - 1))) >> s) << 16) + (u32)(((lo) + (1 << (s - 1))) >> s))
		k.duv = PK(L.dv, L.du, 8); k.uvy = PK(L.v, L.u, 8); k.stride = FBMAXW * 2; k.tex = X.tex; k.clut = X.clut; k.rb = k.gg = k.drb = k.dgg = k.rby = k.ggy = 0;
		if (gs) { k.drb = PK(L.db, L.dr, 9); k.rby = PK(L.b, L.r, 9); k.dgg = ((u32)((L.dg + 256) >> 9) << 16) - 1; k.ggy = (u32)((L.g + 256) >> 9) << 16; } }
	d = c->y - a->y; d02 = d > 0 && d <= 8192 ? (int)(((s64)(c->x - a->x) * s_rcpy[d]) >> 12) : 0;          // 16.16 per 1/1 line, x in 1/16 -> 16.16
	x02 = (a->x << 12) + (int)(((s64)d02 * (y * 16 - a->y)) >> 4);
	yb = (b->y + 15) >> 4; if (yb > yc) yb = yc;
	row = T.base + y * T.stride;
	for (i = 0; i < 2; i++) {
		int ye = i ? yc : yb; const Vtx *p = i ? b : a, *q = i ? c : b; int e, de;
		if (y >= ye) continue;
		d = q->y - p->y; de = d > 0 && d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0;
		e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4);
		if (area > 0) { xl = x02; dl = d02; xr = e; dr = de; } else { xl = e; dl = de; xr = x02; dr = d02; }
		if (box) { int n = ye - y; k.n = n; k.xl = xl + 0xffff - (bx << 16); k.xr = xr + 0xffff - (bx << 16); k.dl = dl; k.dr = dr; k.row = row + bx;
			{ int u = bu + bx * L.du + y * L.u, v = bv + bx * L.dv + y * L.v; k.uv = ((u32)(v >> 8) << 16) + ((u32)(u >> 8) & 0xffff); }
			if (gs) { int r = br + bx * L.dr + y * L.r, g = bg + bx * L.dg + y * L.g, b_ = bb + bx * L.db + y * L.b; k.rb = ((u32)(b_ >> 9) << 16) + ((u32)(r >> 9) & 0xffff); k.gg = (u32)(g >> 9) << 16; }
			s_boxFn(&k); x02 += d02 * n; row += n * FBMAXW; y = ye; continue; }
		if (s_rowFn) { Rows w; w.xl = xl; w.xr = xr; w.dl = dl; w.dr = dr; w.n = ye - y; w.row = row; w.du = L.du; w.dv = L.dv; w.uy = L.u; w.vy = L.v; w.u = bu + y * L.u; w.v = bv + y * L.v;
			if (gs) { w.r = br + y * L.r; w.g = bg + y * L.g; w.b = bb + y * L.b; w.dr_ = L.dr; w.dg_ = L.dg; w.db_ = L.db; w.ry = L.r; w.gy = L.g; w.by = L.b; }
			s_rowFn(&w); x02 += d02 * w.n; row += w.n * FBMAXW; y = ye; continue; }
		for (; y < ye; y++, row += T.stride, xl += dl, xr += dr) {
			int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
			if (p0 < T.x0) p0 = T.x0;
			if (p1 > T.x1) p1 = T.x1;
			if (p0 >= p1) continue;
			if (tex) { G.u = bu + p0 * L.du + y * L.u; G.v = bv + p0 * L.dv + y * L.v; }
			if (gs) {
				int w = p1 - p0 - 1, k;
				G.r = br + p0 * L.dr + y * L.r; G.g = bg + p0 * L.dg + y * L.g; G.b = bb + p0 * L.db + y * L.b;
#define CL(f, df) k = G.f + w * G.df; if (G.f < 0) G.f = 0; else if (G.f > lim) G.f = lim; if (k < 0 || k > 0xffffff) { if (k < 0) k = 0; else k = lim; G.df = w ? (k - G.f) / w : 0; }
				CL(r, dr) CL(g, dg) CL(b, db)
			}
			g_gs.spans++; g_gs.px += p1 - p0; if (tex) g_gs.texpx += p1 - p0; if (gs) g_gs.gpx += p1 - p0;
			fn(row + p0, p1 - p0, &G, flat);
			if (gs) { G.dr = L.dr; G.dg = L.dg; G.db = L.db; }
		}
		if (area > 0) x02 = xl; else x02 = xr;
	} }
}

static void poly(Vtx *v, int n, u32 code, int tpage, int clut) {
	int tex = (code & 4) != 0, gs = (code & 0x10) != 0, sm = (code & 2) ? (tpage >> 5) & 3 : -1, i, tm = 0; u32 flat = 0; SpanFn fn;
	for (i = 0; i < n; i++) { v[i].x = tx(v[i].x + T.ofx); v[i].y = ty(v[i].y + T.ofy); }
	if (tex) {
		setTexture(tpage, clut); tm = X.mode; if (!T.on || (tpage & 15) < 8) feedback(tpage, v, n);
		if (code & 1) gs = 0;
		else {
			if (gs && ((v[0].c ^ v[1].c) & 0xf8f8f8) == 0 && ((v[0].c ^ v[2].c) & 0xf8f8f8) == 0 && (n == 3 || ((v[0].c ^ v[3].c) & 0xf8f8f8) == 0)) gs = 0;
			if (!gs) { if ((v[0].c & 0xf8f8f8) != 0x808080) { if (tm == 1) modPalette(v[0].c); else gs = 1; } }
			if (!(code & 0x10)) for (i = 1; i < n; i++) v[i].c = v[0].c;
		}
	} else { if (gs && !((v[0].c ^ v[1].c) & 0xf8f8f8) && !((v[0].c ^ v[2].c) & 0xf8f8f8) && (n == 3 || !((v[0].c ^ v[3].c) & 0xf8f8f8))) gs = 0;
		if (!gs) flat = flat15(v[0].c); }
	fn = s_spans[X.win][tm][gs][sm + 1]; s_rowFn = tm == 1 && T.on && !X.win ? s_rows[gs][sm + 1] : 0; s_boxFn = s_rowFn && sm < 0 ? gs ? box_1 : box_0 : 0;
	if (s_rowFn && gs) for (i = 0; i < n; i++) { u32 c = v[i].c, k = c & 0xfcfcfc; if ((c & 0xff) > 252) c = (c & ~0xffu) | 252; if ((c & 0xff00) > 0xfc00) c = (c & ~0xff00u) | 0xfc00; if ((c & 0xff0000) > 0xfc0000) c = (c & ~0xff0000u) | 0xfc0000; v[i].c = c; (void)k; }
	tri(&v[0], &v[1], &v[2], fn, tex, gs, flat); if (n == 4) tri(&v[1], &v[3], &v[2], fn, tex, gs, flat);
	if (T.on) s_pageStale[T.page] = 1; else s_offDrawn = 1;
}
static void rectp(int x, int y, int w, int h, u32 col, u32 code, int u, int v, int clut) {
	int x0, x1, y0, y1, tex = (code & 4) != 0, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, tm = 0, gs = 0; Grad G; SpanFn fn; u16 *row; u32 flat = 0;
	x += T.ofx; y += T.ofy; x0 = (tx(x) + 15) >> 4; x1 = (tx(x + w) + 15) >> 4; y0 = (ty(y) + 15) >> 4; y1 = (ty(y + h) + 15) >> 4;
	memset(&G, 0, sizeof(G)); g_gs.rects++;
	if (tex) {
		Vtx q[2]; setTexture(activeDrawEnv.tpage, clut); tm = X.mode; q[0].u = u; q[0].v = v; q[1].u = (u + w - 1) & 255; q[1].v = (v + h - 1) & 255;
		if (q[1].u < u) { q[0].u = 0; q[1].u = 255; } if (q[1].v < v) { q[0].v = 0; q[1].v = 255; }
		feedback(activeDrawEnv.tpage, q, 2);
		if (!(code & 1) && (col & 0xf8f8f8) != 0x808080) { if (tm == 1) modPalette(col); else { gs = 1; G.r = (col & 255) << 16; G.g = ((col >> 8) & 255) << 16; G.b = ((col >> 16) & 255) << 16; } }
	} else flat = flat15(col);
	if (x1 > T.x1) x1 = T.x1;
	if (y1 > T.y1) y1 = T.y1;
	{ int cx = x0 < T.x0 ? T.x0 : x0, cy = y0 < T.y0 ? T.y0 : y0, du = T.on ? 512 * 65536 / g_optW : 65536, dv = T.on ? PAGEH * 65536 / g_optH : 65536;
	int un = (u << 16) + (cx - x0) * du + (du >> 2), vn = (v << 16) + (cy - y0) * dv + (dv >> 2);
	if (cx >= x1 || cy >= y1) return;
	fn = s_spans[X.win][tm][gs][sm + 1]; row = T.base + cy * T.stride; G.du = du;
	for (; cy < y1; cy++, row += T.stride, vn += dv) { G.u = un; G.v = vn; g_gs.px += x1 - cx; fn(row + cx, x1 - cx, &G, flat); } }
	if (T.on) s_pageStale[T.page] = 1; else s_offDrawn = 1;
}
static void line(int x0, int y0, u32 c0, int x1, int y1, u32 c1, u32 code) {
	int dx, dy, n, i, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, X0, Y0; Grad G; SpanFn fn = s_spans[0][0][1][sm + 1];
	x0 = tx(x0 + T.ofx) << 12; y0 = ty(y0 + T.ofy) << 12; x1 = tx(x1 + T.ofx) << 12; y1 = ty(y1 + T.ofy) << 12;
	dx = (x1 - x0) >> 16; dy = (y1 - y0) >> 16; if (dx < 0) dx = -dx; if (dy < 0) dy = -dy; n = dx > dy ? dx : dy;
	if (n > 2048) return;
	memset(&G, 0, sizeof(G)); { int k = n ? n : 1; dx = (x1 - x0) / k; dy = (y1 - y0) / k;
	int r = (c0 & 255) << 16, g = ((c0 >> 8) & 255) << 16, b = ((c0 >> 16) & 255) << 16, dr = ((int)(c1 & 255) - (int)(c0 & 255)) * 65536 / k,
	    dg = ((int)((c1 >> 8) & 255) - (int)((c0 >> 8) & 255)) * 65536 / k, db = ((int)((c1 >> 16) & 255) - (int)((c0 >> 16) & 255)) * 65536 / k;
	for (i = 0; i <= n; i++, x0 += dx, y0 += dy, r += dr, g += dg, b += db) { X0 = (x0 + 0x8000) >> 16; Y0 = (y0 + 0x8000) >> 16;
		if (X0 < T.x0 || X0 >= T.x1 || Y0 < T.y0 || Y0 >= T.y1) continue;
		G.r = r; G.g = g; G.b = b; fn(T.base + Y0 * T.stride + X0, 1, &G, 0); } }
	g_gs.px += n; if (T.on) s_pageStale[T.page] = 1; else s_offDrawn = 1;
}

// ---- packets -------------------------------------------------------------------------------------------------------
CIN void xy(Vtx *v, u32 w) { v->x = (s16)w; v->y = (s16)(w >> 16); }
static int sext11(u32 v) { v &= 0x7ff; return (int)(v ^ 0x400) - 0x400; }

int MoveImage(RECT16 *r, int x, int y); int LoadImage(RECT16 *r, void *p); int ClearImage(RECT16 *r, u8 a, u8 b, u8 c);

// one command; returns its length in words, 0 = unknown
static int command(const u32 *p, int left) {
	u32 w = p[0], code = w >> 24; Vtx v[4];
	switch (code >> 5) {
	case 0:
		if (code == 1) { RECT16 r; if (left < 5) return left; r.x = (s16)p[2]; r.y = (s16)(p[2] >> 16); r.w = (s16)p[4]; r.h = (s16)(p[4] >> 16);
			MoveImage(&r, p[3] & 0xffff, p[3] >> 16); return 5; }
		if (code == 2) { RECT16 r; r.x = (s16)p[1]; r.y = (s16)(p[1] >> 16); r.w = (s16)p[2]; r.h = (s16)(p[2] >> 16); ClearImage(&r, w, w >> 8, w >> 16); return 3; }
		return 1;
	case 1: {
		int n = (code & 8) ? 4 : 3, tex = code & 4, gs = code & 0x10, i, k = 0, tp = activeDrawEnv.tpage, cl = 0, len = 1 + n + (tex ? n : 0) + (gs ? n - 1 : 0); u32 c = w & 0xffffff;
		if (len > left) return 0;
		for (i = 0; i < n; i++) {
			if (i == 0) k++; else if (gs) c = p[k++] & 0xffffff;
			v[i].c = c; xy(&v[i], p[k++]);
			if (tex) { u32 t = p[k++]; v[i].u = t & 255; v[i].v = (t >> 8) & 255; if (i == 0) cl = t >> 16; else if (i == 1) tp = t >> 16; }
		}
		if (tex) { activeDrawEnv.tpage = tp; if (n == 3 && p[1] == 0xffffffffu) return len; }
		if (s_dirtyEnv) setupTarget();
		if (T.on && s_skipDraw) return len;
		for (i = 0; i < n; i++) { v[i].x += 0; }
		poly(v, n, code, tp, cl); return len; }
	case 2: {
		int gs = code & 0x10, k = 1, segs = 0; u32 c0 = w & 0xffffff, c1 = c0, a, b; int n = (code & 8) ? ((code & 4) ? 4 : 3) : 2, len;
		len = (gs ? n * 2 : n + 1) + ((code & 8) ? 1 : 0); if (len > left) return 0;
		if (s_dirtyEnv) setupTarget();
		a = p[k++]; for (segs = 1; segs < n; segs++) { if (gs) c1 = p[k++] & 0xffffff; b = p[k++];
			if (!(T.on && s_skipDraw)) line((s16)a, (s16)(a >> 16), c0, (s16)b, (s16)(b >> 16), c1, code); a = b; c0 = c1; }
		return len; }
	case 3: {
		int tex = code & 4, sz = (code >> 3) & 3, ww, hh, len = 2 + (tex ? 1 : 0) + (sz ? 0 : 1), k = 2, u = 0, vv = 0, cl = 0; if (len > left) return 0;
		if (tex) { u = p[k] & 255; vv = (p[k] >> 8) & 255; cl = p[k] >> 16; k++; }
		if (sz == 0) { ww = (s16)p[k]; hh = (s16)(p[k] >> 16); } else ww = hh = sz == 1 ? 1 : sz == 2 ? 8 : 16;
		if (s_dirtyEnv) setupTarget();
		if (!(T.on && s_skipDraw) && ww > 0 && hh > 0) rectp((s16)p[1], (s16)(p[1] >> 16), ww, hh, w & 0xffffff, code, u, vv, cl);
		return len; }
	case 7: {
		DRAWENV *e = &activeDrawEnv;
		switch (code & 15) {
		case 1: e->tpage = w & 0x1ff; return 1;
		case 2: e->tw.w = w & 31; e->tw.h = (w >> 5) & 31; e->tw.x = (w >> 10) & 31; e->tw.y = (w >> 15) & 31; break;
		case 3: e->clip.w += e->clip.x; e->clip.h += e->clip.y; e->clip.x = w & 1023; e->clip.y = (w >> 10) & 1023; e->clip.w -= e->clip.x; e->clip.h -= e->clip.y; break;
		case 4: e->clip.w = (w & 1023) - e->clip.x + 1; e->clip.h = ((w >> 10) & 1023) - e->clip.y + 1; break;
		case 5: e->ofs[0] = sext11(w); e->ofs[1] = sext11(w >> 11); break;
		default: return 1; }
		s_dirtyEnv = 1; return 1; }
	}
	return 0;
}
static void packet(const u32 *tag) {
	int n = tag[0] >> 24, i = 0; const u32 *p = tag + 1;
	if (n && (p[0] >> 24) == 0xa0) { RECT16 r; r.x = (s16)p[1]; r.y = (s16)(p[1] >> 16); r.w = (s16)p[2]; r.h = (s16)(p[2] >> 16); LoadImage(&r, (void *)((DR_LOAD *)tag)->p); return; }
	while (i < n) { int k = command(p + i, n - i);
		if (!k) { char b[80]; static int c; if (c++ < 20) { snprintf(b, sizeof b, "gpu: unknown command %08x (%d of %d)\n", (unsigned)p[i], i, n); plat_log(b); } return; }
		i += k; }
}
void DrawOTag(void *p) {
	int guard = 0; if (g_GPUDisabledState) return;
	s_dirtyEnv = 1;
	if (activeDrawEnv.isbg) { RECT16 r = activeDrawEnv.clip; ClearImage(&r, activeDrawEnv.r0, activeDrawEnv.g0, activeDrawEnv.b0); }
	for (;;) { const u32 *t = (const u32 *)p; if (t[0] >> 24) packet(t);
		if ((t[0] & 0xffffff) == 0xffffff || ++guard > 200000) break;
		p = NativeGpuLinks_ToHostPointer(t[0]); if (!p) { plat_log("gpu: broken list\n"); break; } }
	if (s_dirtyEnv) setupTarget();
	if (T.on) s_lastPage = T.page;
}
void DrawPrim(void *p) { if (g_GPUDisabledState) return; s_dirtyEnv = 1; packet((const u32 *)p); }

// ---- libgpu --------------------------------------------------------------------------------------------------------
int ClearImage(RECT16 *r, u8 cr, u8 cg, u8 cb) {
	int x = r->x, y = r->y, w = r->w, h = r->h, i, j, p; u16 c = (cr >> 3) | (cg >> 3) << 5 | (cb >> 3) << 10; if (x < 0 || y < 0 || w <= 0 || h <= 0) return 0;
	if (x + w > VW) w = VW - x;
	if (y + h > VH) h = VH - y;
	p = pageOf(x, y, w, h);
	if (p >= 0) {
		int py = p ? PAGE1 : 0, x0 = x * g_optW / 512, x1 = (x + w) * g_optW / 512, y0 = (y - py) * g_optH / PAGEH, y1 = (y - py + h) * g_optH / PAGEH; if (y1 > g_optH) y1 = g_optH;
		if (!s_skipDraw) for (j = y0; j < y1; j++) { u16 *d = s_fb[p] + j * FBMAXW; for (i = x0; i < x1; i++) d[i] = c; }
		s_pageStale[p] = 1; return 0;
	}
	for (j = 0; j < h; j++) { u16 *d = s_vram + (y + j) * VW + x; for (i = 0; i < w; i++) d[i] = c; }
	texSync(x, y, w, h);
	vramChanged(x, y, w, h); return 0;
}
int ClearImage2(RECT16 *r, u8 a, u8 b, u8 c) { return ClearImage(r, a, b, c); }
int LoadImage(RECT16 *r, void *src) {
	const u8 *s = (const u8 *)src; int j, x = r->x, y = r->y, w = r->w, h = r->h, cw; if (!s || w <= 0 || h <= 0 || x < 0 || y < 0 || x >= VW) return 0;
	cw = x + w > VW ? VW - x : w;
	for (j = 0; j < h && y + j < VH; j++) memcpy(s_vram + (y + j) * VW + x, s + j * w * 2, cw * 2);
	texSync(x, y, cw, h); vramChanged(x, y, cw, h); return 0;
}
int LoadImage2(RECT16 *r, void *p) { return LoadImage(r, p); }
int MoveImage(RECT16 *r, int dx, int dy) {
	int j, w = r->w, h = r->h, k; if (w <= 0 || h <= 0 || r->x < 0 || r->y < 0 || dx < 0 || dy < 0 || r->x + w > VW || dx + w > VW) return 0;
	if (r->y + h > VH) h = VH - r->y;
	if (dy + h > VH) h = VH - dy;
	needVram(r->x, r->y, w, h);
	for (j = 0; j < h; j++) { k = dy > r->y ? h - 1 - j : j; memmove(s_vram + (dy + k) * VW + dx, s_vram + (r->y + k) * VW + r->x, w * 2); }
	texSync(dx, dy, w, h); vramChanged(dx, dy, w, h); return 0;
}
int StoreImage(RECT16 *r, u32 *p) {
	u8 *d = (u8 *)p; int j; needVram(r->x, r->y, r->w, r->h);
	for (j = 0; j < r->h && r->y + j < VH; j++) memcpy(d + j * r->w * 2, s_vram + (r->y + j) * VW + r->x, r->w * 2);
	return 0;
}
int StoreImage2(RECT16 *r, u32 *p) { return StoreImage(r, p); }
int DrawSync(int mode) { (void)mode; if (drawsync_callback) drawsync_callback(); return 0; }
int ResetGraph(int mode) { if (!s_rcp[0]) initTables(); if (mode == 0) { g_GPUDisabledState = 0; memset(s_fb, 0, sizeof(s_fb)); } return 0; }
int SetGraphDebug(int l) { (void)l; return 0; }
u32 *ClearOTagR(u32 *ot, int n) {
	int i; u32 t; if (n == 0) return NULL;
	ot[0] = 0xffffff; if (n < 2) return NULL;
	t = NativeGpuLinks_FromHostPointer(ot); for (i = 1; i < n; i++, t += 4) ot[i] = t;
	return NULL;
}
u32 *ClearOTag(u32 *ot, int n) {
	int i; if (n == 0) return NULL;
	for (i = 0; i < n - 1; i++) ot[i] = NativeGpuLinks_FromHostPointer(ot + i + 1);
	ot[n - 1] = 0xffffff; return NULL;
}
void SetDispMask(int m) { g_GPUDisabledState = m == 0; }
DISPENV *GetDispEnv(DISPENV *e) { *e = activeDispEnv; return e; }
DISPENV *PutDispEnv(DISPENV *e) { activeDispEnv = *e; return e; }
DRAWENV *PutDrawEnv(DRAWENV *e) { activeDrawEnv = *e; s_dirtyEnv = 1; return e; }
u32 DrawSyncCallback(void (*f)(void)) { u32 o = (u32)drawsync_callback; drawsync_callback = f; return o; }
void SetDrawEnv(DR_ENV *d, DRAWENV *env) {
	int n = 6;
	d->code[0] = ((env->clip.y & 0x3FF) << 10) | (env->clip.x & 0x3FF) | 0xE3000000;
	d->code[1] = (((env->clip.y + env->clip.h - 1) & 0x3FF) << 10) | ((env->clip.x + env->clip.w - 1) & 0x3FF) | 0xE4000000;
	d->code[2] = ((env->ofs[1] & 0x7FF) << 11) | (env->ofs[0] & 0x7FF) | 0xE5000000;
	d->code[3] = ((env->dtd != 0) << 9) | ((env->dfe != 0) << 10) | (env->tpage & 0x1FF) | 0xE1000000;
	d->code[4] = 32 * (((256 - env->tw.h) >> 3) & 0x1F) | (((256 - env->tw.w) >> 3) & 0x1F) | (((env->tw.y >> 3) & 0x1F) << 15) | (((env->tw.x >> 3) & 0x1F) << 10) | 0xE2000000;
	d->code[5] = 0xE6000000;
	if (env->isbg) { d->code[6] = 0x60000000u | env->r0 | ((u32)env->g0 << 8) | ((u32)env->b0 << 16);
		d->code[7] = (u32)(u16)(env->clip.x - env->ofs[0]) | ((u32)(u16)(env->clip.y - env->ofs[1]) << 16); d->code[8] = (u32)(u16)env->clip.w | ((u32)env->clip.h << 16); n = 9; }
	setlen(d, n);
}

// ---- showing a picture ---------------------------------------------------------------------------------------------
static int s_pin, s_pinRect[4], s_pinCustom;
void NativeRenderer_UpdateVRAM(void) {}
void NativeRenderer_ClearVRAM(int x, int y, int w, int h, u8 r, u8 g, u8 b) { RECT16 q; q.x = x; q.y = y; q.w = w; q.h = h; ClearImage(&q, r, g, b); }
static void showVram(int x, int y, int w, int h) {
	int i, j, st = w * 65536 / g_optW; needVram(x, y, w, h);
	for (j = 0; j < g_optH; j++) { int sy = y + j * h / g_optH; const u16 *s = s_vram + (sy & (VH - 1)) * VW + x; u16 *d = s_view + j * FBMAXW; for (i = 0; i < g_optW; i++) d[i] = s[(i * st) >> 16]; }
	plat_present(s_view, g_optW, g_optH, FBMAXW);
}
void Platform_BeginFrame(void) {}
int Platform_BeginScene(void) { return 1; }
void game_hook(void);
void Platform_EndFrame(void) {
	game_hook();
	if (s_pin > 0) { if (s_pinCustom) showVram(s_pinRect[0], s_pinRect[1], s_pinRect[2], s_pinRect[3]); else showVram(activeDispEnv.disp.x, activeDispEnv.disp.y, activeDispEnv.disp.w, activeDispEnv.disp.h);
		if (--s_pin <= 0) s_pinCustom = 0; return; }
	plat_present(s_fb[s_lastPage], g_optW, g_optH, FBMAXW);
}
void Platform_EndScene(void) { Platform_EndFrame(); }
void Platform_PinVRAMDisplayFrames(int n) { if (n > s_pin) { s_pin = n; s_pinCustom = 0; } }
void Platform_PinVRAMDisplayRect(int x, int y, int w, int h, int n) { if (n <= 0 || w <= 0 || h <= 0) return; s_pinRect[0] = x; s_pinRect[1] = y; s_pinRect[2] = w; s_pinRect[3] = h; s_pin = n; s_pinCustom = 1; }
void Platform_PresentVRAMDisplay(void) { Platform_PinVRAMDisplayFrames(1); Platform_EndFrame(); }
