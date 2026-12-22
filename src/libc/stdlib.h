#ifndef PC_STDLIB_H
#define PC_STDLIB_H
#include <stddef.h>
#define malloc c_malloc
#define calloc c_calloc
#define realloc c_realloc
#define free c_free
#define exit c_exit
#define abort c_abort
#define atexit(f) 0
#define getenv(s) ((char *)0)
#define qsort c_qsort
void *c_malloc(size_t); void *c_calloc(size_t, size_t); void *c_realloc(void *, size_t); void c_free(void *);
void c_exit(int) __attribute__((noreturn)); void c_abort(void) __attribute__((noreturn));
void c_qsort(void *, size_t, size_t, int (*)(const void *, const void *));
static inline int abs(int v) { return v < 0 ? -v : v; }
int c_atoi(const char *);
#define atoi c_atoi
#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0
#endif
