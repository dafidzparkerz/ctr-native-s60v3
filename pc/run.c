/* The phone's ARM code in Unicorn, with an ARM11 time estimate.  run <elf> <data dir> <script> <out dir> [from picture] [to picture]
   Cost: 1 cycle per instruction + a stall per load from a 16 KB / 4 way data cache miss. */
#include <unicorn/unicorn.h>
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
typedef uint32_t u32; typedef uint8_t u8; typedef uint16_t u16;
#define B0 0x10000000u
#define SZ 0x11000000u
#define CS 0x1000000
#define G(a) ((void *)(gm + ((u32)(a) - B0)))
static u8 *gm; static uc_engine *uc; static FILE *ft[64]; static char *root, *out; static Elf32_Sym *sy; static char *st; static int ns;
static struct { int t; unsigned b; char shot[32]; int end; } ev[512]; static int nev, cur; static unsigned btn; static unsigned long long now; static char want[32]; static int pics, from = 1 << 30, to = 1 << 30, on;
static u32 nosym; static int W = 320, H = 216; static u32 *ins, *mis; static long tins, tmis; static double mhz = 600, stall = 100;
static u32 reg(int r) { u32 v; uc_reg_read(uc, r <= 12 ? UC_ARM_REG_R0 + r : r == 13 ? UC_ARM_REG_SP : r == 14 ? UC_ARM_REG_LR : UC_ARM_REG_PC, &v); return v; }
static void stackUse(void) { static unsigned b[0x100000 / 4]; int i; uc_mem_read(uc, 0x10000000 + 0x0f000000 - 0x100000, b, sizeof b); for (i = 0; i < 0x40000 && !b[i]; i++) ; printf("stack used: %d bytes\n", 0x100000 - 0x1000 - i * 4); }
static void wreg(int r, u32 v) { uc_reg_write(uc, UC_ARM_REG_R0 + r, &v); }
static int cmp(const void *a, const void *b) { u32 x = ((Elf32_Sym *)a)->st_value, y = ((Elf32_Sym *)b)->st_value; return x < y ? -1 : x > y; }
static int fidx(u32 a) { int l = 0, h = ns - 1; while (l < h) { int m = (l + h + 1) / 2; if (sy[m].st_value <= a) l = m; else h = m - 1; } return l; }
static void die(const char *m) { u32 sp = reg(13), i, n; printf("STOP: %s\n pc %s+%x lr %s\n", m, st + sy[fidx(reg(15))].st_name, reg(15) - sy[fidx(reg(15))].st_value, st + sy[fidx(reg(14))].st_name); for (i = 0; i < 13; i++) printf(" r%d=%x", i, reg(i)); puts(""); for (i = n = 0; i < 900 && n < 16; i++) { u32 v = *(u32 *)G(sp + i * 4); if (v > B0 && v < sy[ns - 1].st_value) { printf("  %s\n", st + sy[fidx(v)].st_name); n++; } } fflush(stdout); exit(2); }
static void step(void) { int vb = now / 16718; while (cur < nev && ev[cur].t <= vb) { if (ev[cur].end) { stackUse(); printf("end: %d pictures\n", pics); exit(0); } if (ev[cur].shot[0]) strcpy(want, ev[cur].shot); else btn = ev[cur].b; cur++; } }
static void path(char *o, u32 a) { char *s = G(a); if (strncmp(s, "/d", 2)) { printf("relative name refused, as on the phone: %s\n", s); sprintf(o, "/nonexistent/%s", s); return; } sprintf(o, "%s/%s", root, s + 2); }
static u32 tag[128][4]; static u8 rr[128]; static uc_hook hb, hm; static int restart;
static void onblock(uc_engine *u, uint64_t a, uint32_t sz, void *d) { ins[(a - B0) >> 2] += sz >> 2; }
static void onmem(uc_engine *u, uc_mem_type t, uint64_t a, int sz, int64_t v, void *d) { u32 l = a >> 5, s = l & 127; int i; for (i = 0; i < 4; i++) if (tag[s][i] == l) return; if (t == UC_MEM_WRITE) return; tag[s][rr[s]++ & 3] = l; { u32 pc = reg(15); mis[(pc - B0) >> 2]++; } }
static void report(void) {
	static double fi[60000], fm[60000]; static int ord[60000]; int i, j, n = to - from; u32 lim = CS / 4; double ti = 0, tm = 0;
	for (u32 a = 0; a < lim; a++) if (ins[a] | mis[a]) { int f = fidx(B0 + a * 4); fi[f] += ins[a]; fm[f] += mis[a]; }
	for (i = 0; i < ns; i++) { ord[i] = i; ti += fi[i]; tm += fm[i]; }
	printf("%d pictures: %.2f M instructions, %.0f misses each -> %.1f ms at %.0f MHz (E63 369 MHz: %.1f ms)\n", n, ti / n / 1e6, tm / n, (ti + tm * stall) / n / mhz / 1e3, mhz, (ti + tm * stall * 0.65) / n / 369e3);
	for (i = 0; i < 45; i++) { int b = i; for (j = i; j < ns; j++) if (fi[ord[j]] + fm[ord[j]] * stall > fi[ord[b]] + fm[ord[b]] * stall) b = j; j = ord[i]; ord[i] = ord[b]; ord[b] = j; j = ord[i]; printf("%6.2f ms  %7.0f ins %6.0f miss  %s\n", (fi[j] + fm[j] * stall) / n / mhz / 1e3, fi[j] / n, fm[j] / n, st + sy[j].st_name); }
	fflush(stdout); }
static void svc(uc_engine *u, uint32_t no, void *d) {
	u32 k, a = reg(0), b = reg(1), c = reg(2), e = reg(3), r = 0; char p[600], q[600]; struct stat sb; int i; if (no != 2) die("exception"); k = *(u32 *)G(reg(15) - 4) & 0xffffff;
	switch (k) {
	case 1: path(p, a); for (i = 1; ft[i]; i++) ; ft[i] = fopen(p, b == 0 ? "rb" : b == 1 ? "wb+" : "rb+"); if (ft[i] && !stat(p, &sb) && S_ISDIR(sb.st_mode)) { fclose(ft[i]); ft[i] = 0; } r = ft[i] ? i : -1; break;
	case 2: fseek(ft[a], b, 0); r = fread(G(c), 1, e, ft[a]); break; case 3: fseek(ft[a], b, 0); r = fwrite(G(c), 1, e, ft[a]); break;
	case 4: fseek(ft[a], 0, 2); r = ftell(ft[a]); break; case 5: fclose(ft[a]); ft[a] = 0; break; case 6: path(p, a); r = remove(p); break; case 7: path(p, a); path(q, b); r = rename(p, q); break; case 8: path(p, a); r = mkdir(p, 0755); break;
	case 9: path(p, a); if (stat(p, &sb)) r = 0; else { r = S_ISDIR(sb.st_mode) ? 2 : 1; *(u32 *)G(b) = sb.st_size; } break;
	case 10: { DIR *D; struct dirent *x; char *o = G(b); int n = 0; path(p, a); D = opendir(p); if (D) { while ((x = readdir(D))) if (n + strlen(x->d_name) + 1 < c) { strcpy(o + n, x->d_name); n += strlen(x->d_name) + 1; } closedir(D); } r = n; break; }
	case 11: printf("exit %d after %d pictures\n", a, pics); fflush(stdout); exit(0);
	case 20: r = now; wreg(1, now >> 32); break; case 21: now += a; step(); break;
	case 22: if (nosym) *(u32 *)G(nosym) = pics + 3 < from && from < 1 << 30; case 26: pics += k == 22; now += 1000; step(); if (pics == from) { memset(ins, 0, CS); memset(mis, 0, CS); on = 1; restart = 1; } if (pics == to) { report(); stackUse(); exit(0); }
		if (want[0]) { FILE *f; int x, y; u16 *px = G(a); sprintf(p, "%s/%s.ppm", out, want); f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", b, c); for (y = 0; y < c; y++) for (x = 0; x < b; x++) { u32 v = px[y * e + x]; fputc((v & 31) << 3, f); fputc((v >> 5 & 31) << 3, f); fputc((v >> 10 & 31) << 3, f); } fclose(f); printf("shot %s = picture %d\n", want, pics); want[0] = 0; } break;
	case 23: r = btn; break; case 24: fputs(G(a), stdout); break; case 25: if (a == 4) r = getenv("GT") != 0; else r = a == 0 ? W : a == 1 ? H : a == 2 ? (getenv("LEV") ? atoi(getenv("LEV")) : -1) : (getenv("MODE") ? strtol(getenv("MODE"), 0, 16) : 0x400000); break; default: die("svc?"); }
	wreg(0, r); if (restart) uc_emu_stop(uc); }
static bool bad(uc_engine *u, uc_mem_type t, uint64_t a, int s, int64_t v, void *d) { char m[60]; sprintf(m, "bad address %llx", (long long)a); die(m); return false; }
int main(int c, char **v) {
	FILE *f; u8 *e; long n; Elf32_Ehdr *eh; Elf32_Phdr *ph; Elf32_Shdr *sh; int i, k; uc_hook h; char l[128]; u32 x, pc; uc_err er; if (c < 5) return 1; root = v[2]; out = v[4]; if (c > 6) { from = atoi(v[5]); to = atoi(v[6]); } if (getenv("W")) W = atoi(getenv("W")); if (getenv("H")) H = atoi(getenv("H"));
	f = fopen(v[3], "r"); while (fgets(l, sizeof l, f)) { char a[32] = "", b[32] = ""; int t; if (sscanf(l, "%d %31s %31s", &t, a, b) < 2) continue; ev[nev].t = t; if (!strcmp(a, "shot")) strcpy(ev[nev].shot, b); else if (!strcmp(a, "end")) ev[nev].end = 1; else ev[nev].b = strtoul(a, 0, 16); nev++; } fclose(f);
	f = fopen(v[1], "rb"); fseek(f, 0, 2); n = ftell(f); rewind(f); e = malloc(n); fread(e, 1, n, f); eh = (void *)e; ph = (void *)(e + eh->e_phoff); sh = (void *)(e + eh->e_shoff);
	gm = calloc(1, SZ); ins = calloc(1, CS); mis = calloc(1, CS); if (uc_open(UC_ARCH_ARM, UC_MODE_ARM, &uc)) return 3; uc_ctl_set_cpu_model(uc, UC_CPU_ARM_1136); uc_mem_map_ptr(uc, B0, SZ, UC_PROT_ALL, gm);
	for (i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_LOAD) memcpy(G(ph[i].p_vaddr), e + ph[i].p_offset, ph[i].p_filesz);
	for (i = 0; i < eh->e_shnum; i++) if (sh[i].sh_type == SHT_SYMTAB) { Elf32_Sym *s = (void *)(e + sh[i].sh_offset); int m = sh[i].sh_size / 16; st = (char *)e + sh[sh[i].sh_link].sh_offset; sy = malloc(m * 16); for (k = 0; k < m; k++) { if (!strcmp(st + s[k].st_name, "s_skipDraw")) nosym = s[k].st_value; if (ELF32_ST_TYPE(s[k].st_info) == STT_FUNC && s[k].st_shndx) sy[ns++] = s[k]; } }
	qsort(sy, ns, sizeof *sy, cmp); uc_hook_add(uc, &h, UC_HOOK_INTR, svc, 0, 1, 0); uc_hook_add(uc, &h, UC_HOOK_MEM_UNMAPPED, bad, 0, 1, 0);
	x = B0 + 0x0f000000 - 0x1000; uc_reg_write(uc, UC_ARM_REG_SP, &x); pc = eh->e_entry; setvbuf(stdout, 0, _IOLBF, 0);
	for (;;) { er = uc_emu_start(uc, pc, 0xffffffff, 0, 0); if (er && !restart) die(uc_strerror(er)); if (!restart) break; restart = 0; pc = reg(15); uc_hook_add(uc, &hb, UC_HOOK_BLOCK, onblock, 0, 1, 0); uc_hook_add(uc, &hm, UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, onmem, 0, 1, 0); uc_ctl_flush_tb(uc); }
	return 0; }
