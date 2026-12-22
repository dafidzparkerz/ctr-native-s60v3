// Stands in front of the original header: GTE register moves become plain loads and stores, frequent operations get
// functions of their own (u_gte.c). Same results as the originals (pc/gtetest).
#ifndef COMPAT_INLINE_C_H
#define COMPAT_INLINE_C_H
#include_next <psx/inline_c.h>
#ifndef GTE_ORIGINALS
#include <psx/gtereg.h>
#define GI static inline __attribute__((always_inline))
void gte_rtps_f(void); void gte_rtpt_f(void); void gte_avsz3_f(void);
int gte_o04a2012(void), gte_o0780010(void), gte_o1a8003e(void), gte_o0406012(void), gte_o0f8002a(void), gte_o170000c(void), gte_o0486012(void), gte_o049e012(void), gte_o04a6012(void), gte_o04c6012(void), gte_o048e012(void), gte_o0496012(void), gte_o178000c(void), gte_o04be012(void), gte_o0a00428(void), gte_o04b6012(void), gte_o04ae012(void);
GI void gte_nclip_f(void) { int *r = (int *)gteRegs.CP2D.r; short *s = (short *)&r[12]; int x0 = s[0], y0 = s[1], x1 = s[2], y1 = s[3], x2 = s[4], y2 = s[5];
	r[24] = x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1); gteRegs.CP2C.r[31] = 0; }
GI unsigned MFC2_i(int r) { switch (r) { case 1: case 3: case 5: case 8: case 9: case 10: case 11: return gteRegs.CP2D.r[r] = (int)gteRegs.CP2D.p[r].sw.l;
	case 7: case 16: case 17: case 18: case 19: return gteRegs.CP2D.r[r] = gteRegs.CP2D.p[r].w.l; case 15: return gteRegs.CP2D.r[15] = gteRegs.CP2D.r[14]; case 28: case 29: return MFC2(r); } return gteRegs.CP2D.r[r]; }
GI void MTC2_i(unsigned v, int r) { switch (r) { case 15: case 28: case 30: MTC2(v, r); return; case 31: return; } gteRegs.CP2D.r[r] = v; }
GI void CTC2_i(unsigned v, int r) { switch (r) { case 4: case 12: case 20: case 26: case 27: case 29: case 30: v = (int)(short)v; break; case 31: CTC2(v, r); return; } gteRegs.CP2C.r[r] = v; }
GI int doCOP2_i(int op) { switch (op) { case 0x1400006: gte_nclip_f(); return 1; case 0x0180001: gte_rtps_f(); return 1; case 0x0280030: gte_rtpt_f(); return 1; case 0x158002d: gte_avsz3_f(); return 1;
#define GO(n) case 0x##n: return gte_o##n();
	GO(04a2012) GO(0780010) GO(1a8003e) GO(0406012) GO(0f8002a) GO(170000c) GO(0486012) GO(049e012) GO(04a6012) GO(04c6012) GO(048e012) GO(0496012) GO(178000c) GO(04be012) GO(0a00428) GO(04b6012) GO(04ae012) }
#undef GO
	return doCOP2(op); }
#define MFC2(r) (__builtin_constant_p(r) ? MFC2_i(r) : (MFC2)(r))
#define MFC2_S(r) ((int)MFC2(r))
#define MTC2(v, r) (__builtin_constant_p(r) ? MTC2_i((unsigned)(v), r) : (MTC2)((unsigned)(v), r))
#define MTC2_S(v, r) MTC2(v, r)
#define CTC2(v, r) (__builtin_constant_p(r) ? CTC2_i((unsigned)(v), r) : (CTC2)((unsigned)(v), r))
#define CTC2_S(v, r) CTC2(v, r)
#define CFC2(q) (gteRegs.CP2C.r[q])
#define CFC2_S(q) ((int)gteRegs.CP2C.r[q])
#define doCOP2(op) (__builtin_constant_p(op) ? doCOP2_i(op) : (doCOP2)(op))
#endif
#endif
