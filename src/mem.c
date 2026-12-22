// memory functions for the phone (the emulator has its own in pc/stub.c)
__asm__(".text\n.arm\n.align 2\n.global memcpy\n.type memcpy,%function\n.global __aeabi_memcpy\n.type __aeabi_memcpy,%function\n.global __aeabi_memcpy4\n.type __aeabi_memcpy4,%function\n.global __aeabi_memcpy8\n.type __aeabi_memcpy8,%function\n"
"memcpy:\n__aeabi_memcpy:\n__aeabi_memcpy4:\n__aeabi_memcpy8:\n"
" stmfd sp!, {r0, r4-r9, lr}\n orr r3, r0, r1\n tst r3, #3\n bne 3f\n"
"1: subs r2, r2, #32\n blo 2f\n pld [r1, #64]\n ldmia r1!, {r3-r9, lr}\n stmia r0!, {r3-r9, lr}\n b 1b\n"
"2: adds r2, r2, #32\n beq 9f\n4: subs r2, r2, #4\n ldrhs r3, [r1], #4\n strhs r3, [r0], #4\n bhi 4b\n beq 9f\n add r2, r2, #4\n"
"3: subs r2, r2, #1\n ldrbhs r3, [r1], #1\n strbhs r3, [r0], #1\n bhi 3b\n"
"9: ldmfd sp!, {r0, r4-r9, pc}\n");
void *memcpy(void *, const void *, unsigned);
void *memmove(void *d, const void *s, unsigned n) { unsigned char *a = d; const unsigned char *b = s; if (a <= b || a >= b + n) return memcpy(d, s, n);
	if (!(((unsigned)a | (unsigned)b | n) & 3)) { while (n) { n -= 4; *(unsigned *)(a + n) = *(const unsigned *)(b + n); __asm__(""); } return d; } while (n--) { a[n] = b[n]; __asm__(""); } return d; }
void *memset(void *d, int c, unsigned n) { unsigned char *a = d; unsigned w = (c & 255) * 0x01010101u; while (n && ((unsigned)a & 3)) { *a++ = c; n--; __asm__(""); }
	for (; n >= 16; n -= 16, a += 16) { ((unsigned *)a)[0] = w; ((unsigned *)a)[1] = w; ((unsigned *)a)[2] = w; ((unsigned *)a)[3] = w; __asm__(""); } for (; n >= 4; n -= 4, a += 4) { *(unsigned *)a = w; __asm__(""); } while (n--) { *a++ = c; __asm__(""); } return d; }
int memcmp(const void *a, const void *b, unsigned n) { const unsigned char *p = a, *q = b; for (; n; n--, p++, q++) if (*p != *q) return *p - *q; return 0; }
#define A(n, s, c) void n s { c; }
A(__aeabi_memmove, (void *d, const void *s, unsigned n), memmove(d, s, n)) A(__aeabi_memmove4, (void *d, const void *s, unsigned n), memmove(d, s, n)) A(__aeabi_memmove8, (void *d, const void *s, unsigned n), memmove(d, s, n))
A(__aeabi_memset, (void *d, unsigned n, int c), memset(d, c, n)) A(__aeabi_memset4, (void *d, unsigned n, int c), memset(d, c, n)) A(__aeabi_memset8, (void *d, unsigned n, int c), memset(d, c, n))
A(__aeabi_memclr, (void *d, unsigned n), memset(d, 0, n)) A(__aeabi_memclr4, (void *d, unsigned n), memset(d, 0, n)) A(__aeabi_memclr8, (void *d, unsigned n), memset(d, 0, n))
