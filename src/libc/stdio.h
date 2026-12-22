#ifndef PC_STDIO_H
#define PC_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct CFile FILE;
extern FILE *const c_stdout, *const c_stderr;
#define stdout c_stdout
#define stderr c_stderr
#define stdin ((FILE *)0)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define EOF (-1)
#define fopen c_fopen
#define fclose c_fclose
#define fread c_fread
#define fwrite c_fwrite
#define fseek c_fseek
#define ftell c_ftell
#define fflush c_fflush
#define feof c_feof
#define ferror c_ferror
#define printf c_printf
#define fprintf c_fprintf
#define snprintf c_snprintf
#define sprintf c_sprintf
#define vsnprintf c_vsnprintf
#define remove c_remove
#define rename c_rename
#define fputs c_fputs
#define puts c_puts
FILE *c_fopen(const char *, const char *); int c_fclose(FILE *); size_t c_fread(void *, size_t, size_t, FILE *); size_t c_fwrite(const void *, size_t, size_t, FILE *);
int c_fseek(FILE *, long, int); long c_ftell(FILE *); int c_fflush(FILE *); int c_feof(FILE *); int c_ferror(FILE *);
int c_sprintf(char *, const char *, ...); int c_printf(const char *, ...); int c_fprintf(FILE *, const char *, ...); int c_snprintf(char *, size_t, const char *, ...); int c_vsnprintf(char *, size_t, const char *, va_list);
int c_remove(const char *); int c_rename(const char *, const char *); int c_fputs(const char *, FILE *); int c_puts(const char *);
#ifdef __cplusplus
}
#endif
#if !defined(PC_CARDIO)
#define PC_CARDIO
static inline int c_lseek(int a, int b, int c) { return -1; }
static inline int c_nop3(int a, const void *b, int c) { return -1; }
#endif
#endif
