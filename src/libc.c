// Small C library for the ARM build: only what the game uses
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include "sys_api.h"
#include "plat_api.h"
int c_errno;
size_t c_strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
int c_strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int c_strncmp(const char *a, const char *b, size_t n) { while (n && *a && *a == *b) a++, b++, n--; return n ? (unsigned char)*a - (unsigned char)*b : 0; }
char *c_strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
char *c_strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *c_strcat(char *d, const char *s) { c_strcpy(d + c_strlen(d), s); return d; }
char *c_strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *c_strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
char *c_strstr(const char *s, const char *f) { size_t n = c_strlen(f); for (; *s; s++) if (!c_strncmp(s, f, n)) return (char *)s; return n ? 0 : (char *)s; }
void *c_memchr(const void *p, int c, size_t n) { const unsigned char *s = p; for (; n; n--, s++) if (*s == (unsigned char)c) return (void *)s; return 0; }
void *c_malloc(size_t n) { return p_alloc(n ? n : 1); }
void *c_calloc(size_t a, size_t b) { void *p = c_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void c_free(void *p) { if (p) p_free(p); }
void *c_realloc(void *p, size_t n) { (void)p; (void)n; plat_log("realloc not available\n"); return 0; }
void c_exit(int c) { p_exit(c); for (;;) ; }
void c_abort(void) { plat_log("abort\n"); p_exit(99); for (;;) ; }
int c_atoi(const char *s) { int v = 0, g = 0; while (*s == ' ') s++; if (*s == '-') { g = 1; s++; } while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0'; return g ? -v : v; }
void c_qsort(void *b, size_t n, size_t w, int (*f)(const void *, const void *)) { char *a = b; size_t i, j, k; for (i = 1; i < n; i++) for (j = i; j && f(a + (j - 1) * w, a + j * w) > 0; j--) for (k = 0; k < w; k++) { char t = a[j * w + k]; a[j * w + k] = a[(j - 1) * w + k]; a[(j - 1) * w + k] = t; } }

struct CFile { int h, pos, size, wr, eof, err, bpos, blen; unsigned char *buf; };
#define BUFSZ 4096
static struct CFile s_con[2]; FILE *const c_stdout = &s_con[0]; FILE *const c_stderr = &s_con[1];
FILE *c_fopen(const char *n, const char *m) { FILE *f; int w = m[0] == 'w', k = w; if (m[0] == 'a' || c_strchr(m, '+')) k = w ? 1 : 2; { int h = p_open(n, k); if (h < 0) { c_errno = ENOENT; return 0; }
	f = c_malloc(sizeof *f); if (!f) { p_close(h); return 0; } memset(f, 0, sizeof *f); f->h = h; f->wr = k != 0; f->size = w ? 0 : p_size(h); if (m[0] == 'a') f->pos = f->size; f->bpos = -1; return f; } }
int c_fclose(FILE *f) { if (!f) return -1; p_close(f->h); c_free(f->buf); c_free(f); return 0; }
size_t c_fread(void *d, size_t s, size_t n, FILE *f) {
	int want = s * n, got = 0; unsigned char *o = d; if (!want) return 0;
	while (want > 0) {
		if (f->buf && f->pos >= f->bpos && f->bpos >= 0 && f->pos < f->bpos + f->blen) { int k = f->bpos + f->blen - f->pos; if (k > want) k = want; memcpy(o, f->buf + f->pos - f->bpos, k); o += k; f->pos += k; got += k; want -= k; continue; }
		if (want >= BUFSZ) { int k = p_read(f->h, f->pos, o, want); if (k <= 0) { f->eof = 1; break; } o += k; f->pos += k; got += k; want -= k; if (want) { f->eof = 1; break; } continue; }
		if (!f->buf && !(f->buf = c_malloc(BUFSZ))) { f->err = 1; break; }
		f->bpos = f->pos; f->blen = p_read(f->h, f->pos, f->buf, BUFSZ); if (f->blen <= 0) { f->blen = 0; f->bpos = -1; f->eof = 1; break; }
	}
	return got / s; }
size_t c_fwrite(const void *d, size_t s, size_t n, FILE *f) { int k; if (f == c_stdout || f == c_stderr) return n; k = p_write(f->h, f->pos, d, s * n); f->bpos = -1; if (k < 0) { f->err = 1; return 0; } f->pos += k; if (f->pos > f->size) f->size = f->pos; return k / s; }
int c_fseek(FILE *f, long o, int w) { int p = w == 0 ? o : w == 1 ? f->pos + o : f->size + o; if (p < 0) return -1; f->pos = p; f->eof = 0; return 0; }
long c_ftell(FILE *f) { return f->pos; } int c_fflush(FILE *f) { (void)f; return 0; } int c_feof(FILE *f) { return f->eof; } int c_ferror(FILE *f) { return f->err; }
int c_remove(const char *n) { return p_remove(n); } int c_rename(const char *a, const char *b) { return p_rename(a, b); }
int c_stat(const char *n, struct stat *s) { int z = 0, k = p_stat(n, &z); if (!k) { c_errno = ENOENT; return -1; } s->st_mode = k; s->st_size = z; return 0; }
int c_mkdir(const char *n, int m) { (void)m; return p_mkdir(n); }
struct CDir { struct dirent e; int pos, len; char names[8192]; };
DIR *c_opendir(const char *n) { DIR *d; int z; if (p_stat(n, &z) != 2) return 0; d = c_malloc(sizeof *d); if (!d) return 0; d->pos = 0; d->len = p_list(n, d->names, sizeof d->names); return d; }
struct dirent *c_readdir(DIR *d) { if (d->pos >= d->len) return 0; c_strncpy(d->e.d_name, d->names + d->pos, 255); d->e.d_name[255] = 0; d->pos += c_strlen(d->names + d->pos) + 1; return &d->e; }
int c_closedir(DIR *d) { c_free(d); return 0; }

int c_vsnprintf(char *o, size_t cap, const char *f, va_list a) {
	size_t n = 0; char t[24];
#define PUT(c) do { if (n + 1 < cap) o[n] = (c); n++; } while (0)
	for (; *f; f++) {
		int left = 0, zero = 0, w = 0, prec = -1, neg = 0, plus = 0, k, l = 0; const char *s = t; unsigned v;
		if (*f != '%') { PUT(*f); continue; } f++;
		for (;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+') plus = 1; else if (*f == ' ' || *f == '#') ; else break; }
		if (*f == '*') { w = va_arg(a, int); f++; } else while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
		if (*f == '.') { f++; prec = 0; if (*f == '*') { prec = va_arg(a, int); f++; } else while (*f >= '0' && *f <= '9') prec = prec * 10 + *f++ - '0'; }
		while (*f == 'l' || *f == 'h' || *f == 'z') { if (*f == 'l') l++; f++; }
		switch (*f) {
		case 0: goto end;
		case 'd': case 'i': case 'u': case 'x': case 'X': case 'p': { unsigned base = (*f == 'd' || *f == 'i' || *f == 'u') ? 10 : 16; char *e = t + 23; const char *dg = *f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
			v = l > 1 ? (unsigned)va_arg(a, unsigned long long) : va_arg(a, unsigned); if ((*f == 'd' || *f == 'i') && (int)v < 0) { neg = 1; v = -v; }
			*e = 0; do { *--e = dg[v % base]; v /= base; } while (v); while (prec > (int)(t + 23 - e) && e > t + 1) *--e = '0'; s = e; k = t + 23 - e; break; }
		case 'c': t[0] = va_arg(a, int); t[1] = 0; k = 1; break;
		case 's': s = va_arg(a, const char *); if (!s) s = "(null)"; for (k = 0; (prec < 0 || k < prec) && s[k]; k++) ; break;
		case 'f': case 'g': case 'e': (void)va_arg(a, double); s = "?"; k = 1; break;
		default: t[0] = *f; k = 1; }
		if (neg || plus) w--; if (zero && !left) { if (neg) PUT('-'); else if (plus) PUT('+'); neg = plus = 0; }
		if (!left) for (; w > k; w--) PUT(zero ? '0' : ' ');
		if (neg) PUT('-'); else if (plus) PUT('+');
		for (v = 0; (int)v < k; v++) PUT(s[v]);
		if (left) for (; w > k; w--) PUT(' ');
	}
end: if (cap) o[n < cap ? n : cap - 1] = 0; return n; }
int c_snprintf(char *o, size_t c, const char *f, ...) { va_list a; int n; va_start(a, f); n = c_vsnprintf(o, c, f, a); va_end(a); return n; }
int c_printf(const char *f, ...) { char b[400]; va_list a; va_start(a, f); c_vsnprintf(b, sizeof b, f, a); va_end(a); plat_log(b); return 0; }
int c_fprintf(FILE *h, const char *f, ...) { char b[400]; va_list a; va_start(a, f); c_vsnprintf(b, sizeof b, f, a); va_end(a); if (h == c_stdout || h == c_stderr) plat_log(b); else c_fwrite(b, 1, c_strlen(b), h); return 0; }
int c_fputs(const char *s, FILE *h) { return c_fprintf(h, "%s", s); } int c_puts(const char *s) { plat_log(s); plat_log("\n"); return 0; }
__asm__(".text\n.arm\n.align 2\n.global c_setjmp\n.type c_setjmp,%function\nc_setjmp:\n stmia r0, {r4-r11, sp, lr}\n mov r0, #0\n bx lr\n"
	".global c_longjmp\n.type c_longjmp,%function\nc_longjmp:\n ldmia r0, {r4-r11, sp, lr}\n movs r0, r1\n moveq r0, #1\n bx lr\n");
int c_sprintf(char *o, const char *f, ...) { va_list a; int n; va_start(a, f); n = c_vsnprintf(o, 4096, f, a); va_end(a); return n; }
