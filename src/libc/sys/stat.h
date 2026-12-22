#ifndef PC_STAT
#define PC_STAT
struct stat { int st_mode; long st_size; };
#define S_ISREG(m) ((m)==1)
#define S_ISDIR(m) ((m)==2)
#define stat(a, b) c_stat(a, b)
int c_stat(const char *, struct stat *);
#define mkdir(a, b) c_mkdir(a, b)
int c_mkdir(const char *, int);
#endif
