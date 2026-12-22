#include "../src/plat_api.h"
#include "../src/sys_api.h"
int c_snprintf(char *, unsigned, const char *, ...);
unsigned ref(unsigned n, unsigned d, unsigned *r) { unsigned q = 0, m = 0; int i; for (i = 31; i >= 0; i--) { int c = m >> 31; m = m * 2 | (n >> i & 1); if (c || m >= d) { m -= d; q |= 1u << i; } } *r = m; return q; }
