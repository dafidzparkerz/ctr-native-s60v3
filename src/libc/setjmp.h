#ifndef PC_SETJMP
#define PC_SETJMP
typedef int jmp_buf[10];
int c_setjmp(int *) __attribute__((returns_twice)); void c_longjmp(int *, int) __attribute__((noreturn));
#define setjmp c_setjmp
#define longjmp c_longjmp
#endif
