#ifndef PC_UNISTD
#define PC_UNISTD
int c_remove(const char *);
#define unlink(p) c_remove(p)
#define rmdir(p) (-1)
#define close(f) (-1)
#define lseek(a,b,c) (-1)
#define read(a,b,c) (-1)
#define write(a,b,c) (-1)
#endif
