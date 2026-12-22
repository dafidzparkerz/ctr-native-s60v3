// the system calls under libc.c: Symbian (symbian/src) or the PC emulator (pc/run.c)
#ifdef __cplusplus
extern "C" {
#endif
int p_open(const char *path, int mode);               // 0 read, 1 write new, 2 read + write; < 0 = failed
int p_read(int h, int pos, void *b, int n); int p_write(int h, int pos, const void *b, int n);
int p_size(int h); void p_close(int h); int p_remove(const char *path); int p_rename(const char *a, const char *b); int p_mkdir(const char *path);
int p_stat(const char *path, int *size);              // 0 nothing, 1 file, 2 folder
int p_list(const char *dir, char *names, int cap);    // names one after the other, each ends with 0; returns bytes
void *p_alloc(unsigned n); void p_free(void *p); void p_exit(int code);
#ifdef __cplusplus
}
#endif
