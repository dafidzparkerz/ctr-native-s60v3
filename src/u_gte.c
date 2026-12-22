// GTE (geometry processor): the original's functions + fast versions of the frequent ones with the same results
#include "pre.h"
#define GTE_ORIGINALS
#define AI static inline __attribute__((always_inline))
AI int GTE_operator_t(int op); AI int LIM_t(int value, int max, int min, unsigned int flag);
#define GTE_operator GTE_operator_t
#define LIM LIM_t
#include "platform/native_gte_core.c"
#include "platform/native_inline_c.c"
#undef GTE_ORIGINALS
#undef COMPAT_INLINE_C_H
#include "compat/psx/inline_c.h"
#define DEF(n) int gte_o##n(void) { return GTE_operator_t(0x##n); }
DEF(04a2012) DEF(0780010) DEF(1a8003e) DEF(0406012) DEF(0f8002a) DEF(170000c) DEF(0486012) DEF(049e012) DEF(04a6012) DEF(04c6012) DEF(048e012) DEF(0496012) DEF(178000c) DEF(04be012) DEF(0a00428) DEF(04b6012) DEF(04ae012)
#if defined(__arm__)
AI s64 row(unsigned m, unsigned xy, int c, int z) { s64 a = (s64)c * z; int lo = (int)a, hi = (int)(a >> 32); __asm__("smlald %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(m), "r"(xy)); return ((s64)hi << 32) | (unsigned)lo; }
#else
AI s64 row(unsigned m, unsigned xy, int c, int z) { return (s64)((s16)m * (s16)xy) + (s64)((s16)(m >> 16) * (s16)(xy >> 16)) + (s64)c * z; }
#endif
static u8 s_divt[258];
AI u32 divi(u32 n, u32 d) {                                         // gte_divide
	int sh, r1, r2, r3; if (n >= d * 2) return 0x1ffff;
	sh = __builtin_clz(d) - 16; r1 = (d << sh) & 0x7fff; r2 = s_divt[(r1 + 0x40) >> 7] + 0x101; r3 = ((0x80 - (r2 * (r1 + 0x8000))) >> 8) & 0x1ffff;
	{ u32 q = (u32)((((u64)(u32)(((u32)(r2 * r3) + 0x80) >> 8) * (n << sh)) + 0x8000) >> 16); return q > 0x1ffff ? 0x1ffff : q; } }
static void divInit(void) { int i; for (i = 0; i < 257; i++) { int d = (0x8000 + (i << 7)), q; if (i == 256) { s_divt[i] = 0; break; } q = (0x40000 / (i + 0x100) + 1) / 2 - 0x101; s_divt[i] = q < 0 ? 0 : q; (void)d; } }
AI u32 persp(const unsigned *C, unsigned *D, unsigned xy, int z, u32 *flag) {
	u32 f = *flag, h; int m1, m2, m3, sz; s64 px, py; int sx, sy;
	m1 = (int)C[5] + (int)(row(C[0], xy, (s16)C[1], z) >> 12); m2 = (int)C[6] + (int)(row((C[1] >> 16) | (C[2] << 16), xy, (int)C[2] >> 16, z) >> 12); m3 = (int)C[7] + (int)(row(C[3], xy, (s16)C[4], z) >> 12);
	D[25] = m1; D[26] = m2; D[27] = m3;
	if (m1 != (s16)m1) { m1 = m1 < 0 ? -0x8000 : 0x7fff; f |= 1u << 31 | 1 << 24; }
	if (m2 != (s16)m2) { m2 = m2 < 0 ? -0x8000 : 0x7fff; f |= 1u << 31 | 1 << 23; }
	sz = m3; if (sz & ~0xffff) { sz = sz < 0 ? 0 : 0xffff; f |= 1u << 31 | 1 << 18; }
	if (m3 != (s16)m3) { m3 = m3 < 0 ? -0x8000 : 0x7fff; f |= 1 << 22; }
	D[9] = m1; D[10] = m2; D[11] = m3; D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = sz;
	{ u32 hh = C[26] & 0xffff; if (hh >= (u32)sz * 2) { f |= 1u << 31 | 1 << 17; h = 0x1ffff; } else h = divi(hh, sz); }
	px = (s64)(int)C[24] + (s64)m1 * (int)h; py = (s64)(int)C[25] + (s64)m2 * (int)h;
	if (px != (int)px) f |= px > 0 ? 1u << 31 | 1 << 16 : 1u << 31 | 1 << 15;
	if (py != (int)py) f |= py > 0 ? 1u << 31 | 1 << 16 : 1u << 31 | 1 << 15;
	{ int hi = (int)(px >> 32), t = (int)(px >> 16); if (hi > 32767) t = 0x7fffffff; if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= 1u << 31 | 1 << 14; } sx = t;
	  t = (int)(py >> 16); if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= 1u << 31 | 1 << 13; } sy = t; }
	D[12] = D[13]; D[13] = D[14]; D[14] = (sx & 0xffff) | (u32)sy << 16; *flag = f; return h; }
AI void depthq(const unsigned *C, unsigned *D, u32 h, u32 f) { s64 a = (s64)(int)C[28] + (s64)(s16)C[27] * (int)h; int v; if (a != (int)a) f |= a > 0 ? 1u << 31 | 1 << 16 : 1u << 31 | 1 << 15; D[24] = (u32)a;
	v = (int)(a >> 12); if (v < 0 || v > 0x1000) { f |= 1 << 12; v = v < 0 ? 0 : 0x1000; } *(s16 *)&D[8] = v; ((unsigned *)C)[31] = f; }
void gte_rtps_f(void) { unsigned *D = gteRegs.CP2D.r, *C = gteRegs.CP2C.r; u32 f = 0, h; if (!s_divt[0]) divInit(); h = persp(C, D, D[0], (s16)D[1], &f); depthq(C, D, h, f); }
void gte_rtpt_f(void) { unsigned *D = gteRegs.CP2D.r, *C = gteRegs.CP2C.r; u32 f = 0, h; if (!s_divt[0]) divInit(); persp(C, D, D[0], (s16)D[1], &f); persp(C, D, D[2], (s16)D[3], &f); h = persp(C, D, D[4], (s16)D[5], &f); depthq(C, D, h, f); }
void gte_avsz3_f(void) { unsigned *D = gteRegs.CP2D.r, *C = gteRegs.CP2C.r; s64 a = (s64)(s16)C[29] * (int)((D[17] & 0xffff) + (D[18] & 0xffff) + (D[19] & 0xffff)); u32 f = 0; int v; if (a != (int)a) f = a > 0 ? 1u << 31 | 1 << 16 : 1u << 31 | 1 << 15;
	D[24] = (u32)a; v = (int)(a >> 12); if (v & ~0xffff) { v = v < 0 ? 0 : 0xffff; f |= 1u << 31 | 1 << 18; } *(u16 *)&D[7] = v; C[31] = f; }
#ifdef GTETEST
int gte_test(void) {                                                // random registers, both versions, everything must match
	static GTERegisters a, b; static const int ops[] = { 0x0180001, 0x0280030, 0x1400006, 0x158002d }; u32 s = 1; int k, i, o, bad = 0;
#define RN (s = s * 1664525u + 1013904223u, s ^ s >> 13)
	for (k = 0; k < 60000; k++) for (o = 0; o < 4; o++) {
		int sh = RN % 14; for (i = 0; i < 32; i++) { a.CP2D.r[i] = RN; a.CP2C.r[i] = RN; } for (i = 0; i < 6; i++) { a.CP2D.p[i].sw.l >>= sh; a.CP2D.p[i].sw.h >>= sh; }
		for (i = 0; i < 5; i++) { a.CP2C.p[i].sw.l >>= RN % 4; a.CP2C.p[i].sw.h >>= RN % 4; } for (i = 5; i < 8; i++) a.CP2C.p[i].sd >>= 8 + RN % 16; a.CP2C.p[24].sd >>= 6 + RN % 4; a.CP2C.p[25].sd >>= 6 + RN % 4; a.CP2C.p[26].d &= 1023; a.CP2C.p[29].d = (int)(s16)(a.CP2C.p[29].sw.l >> RN % 5);
		gteRegs = a; GTE_operator_t(ops[o]); b = gteRegs; gteRegs = a; if (o == 0) gte_rtps_f(); else if (o == 1) gte_rtpt_f(); else if (o == 2) gte_nclip_f(); else gte_avsz3_f();
		for (i = 0; i < 32; i++) { int m = i == 7 || (i >= 8 && i <= 11) || (i >= 16 && i <= 19) ? 0xffff : -1; if ((b.CP2D.r[i] ^ gteRegs.CP2D.r[i]) & m) { if (bad++ < 8) printf("op %x D%d %x want %x\n", ops[o], i, gteRegs.CP2D.r[i], b.CP2D.r[i]); } }
		if (b.CP2C.r[31] != gteRegs.CP2C.r[31]) if (bad++ < 8) printf("op %x flag %x want %x\n", ops[o], gteRegs.CP2C.r[31], b.CP2C.r[31]); }
	printf("gte test: %d differences\n", bad); return bad; }
#endif
#include "platform/gte_matrix.c"
#include "platform/native_libgte.c"
