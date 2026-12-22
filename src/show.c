// The finished picture (PS1 colours) to the screen or a bitmap of W x H pixels, 16 or 32 bit.
// A picture as wide as the screen is copied line by line with black bars above and below, any other size is stretched to all of it.
#include "plat_api.h"
#define C32(c) (0xff000000u | ((c) & 31) << 19 | ((c) & 0x3e0) << 6 | ((c) >> 7 & 0xf8))
#define C16(c) (((c) & 31) << 11 | ((c) & 0x3e0) << 1 | ((c) >> 10 & 31))
static void line32(unsigned *d, const unsigned short *s, int n) { for (; n >= 8; n -= 8, d += 8, s += 8) { unsigned a = s[0], b = s[1], c = s[2], e = s[3]; __builtin_prefetch(s + 32); d[0] = C32(a); d[1] = C32(b); d[2] = C32(c); d[3] = C32(e); a = s[4]; b = s[5]; c = s[6]; e = s[7]; d[4] = C32(a); d[5] = C32(b); d[6] = C32(c); d[7] = C32(e); } for (; n; n--) { *d++ = C32(*s); s++; } }
static void line16(unsigned short *d, const unsigned short *s, int n) { if (!((unsigned long)d & 2)) for (; n >= 2; n -= 2, d += 2, s += 2) { unsigned a = s[0], b = s[1]; *(unsigned *)d = C16(a) | C16(b) << 16; } for (; n; n--) { *d++ = C16(*s); s++; } }
static void black(char *d, int n) { for (; n >= 4; n -= 4, d += 4) *(unsigned *)d = 0xff000000u; }
static void black16(char *d, int n) { for (; n >= 4; n -= 4, d += 4) *(unsigned *)d = 0; }
void ct_show(void *dst, int pitch, int bits, int W, int H, const unsigned short *p, int w, int h, int st) {
	char *d = dst; int y, x, last = -1; static unsigned lb[640]; static unsigned short xm[640]; static int xw, xW;
	if (w == W && h <= H) { int t = (H - h) / 2;
		for (y = 0; y < H; y++, d += pitch) if (y < t || y >= t + h) { if (bits == 32) black(d, W * 4); else black16(d, W * 2); } else { if (bits == 32) line32((unsigned *)d, p, W); else line16((unsigned short *)d, p, W); p += st; }
		return; }
	if (W > 640) W = 640; if (xw != w || xW != W) { for (x = 0; x < W; x++) xm[x] = x * w / W; xw = w; xW = W; }
	for (y = 0; y < H; y++, d += pitch) { int sy = y * h / H; const unsigned short *s = p + sy * st;
		if (sy != last) { last = sy;
			if (w * 2 == W) {                                                        // twice as wide (Nokia E6): no table, two pixels at a time
				if (bits == 32) { unsigned *o = lb; for (x = 0; x < w; x++, o += 2) { unsigned c = s[x]; c = C32(c); o[0] = c; o[1] = c; } }
				else { unsigned *o = lb; for (x = 0; x < w; x++) { unsigned c = s[x]; c = C16(c); *o++ = c | c << 16; } } }
			else if (bits == 32) for (x = 0; x < W; x++) { unsigned c = s[xm[x]]; lb[x] = C32(c); } else for (x = 0; x < W; x++) { unsigned c = s[xm[x]]; ((unsigned short *)lb)[x] = C16(c); } }
		__builtin_memcpy(d, lb, W * bits / 8); } }
