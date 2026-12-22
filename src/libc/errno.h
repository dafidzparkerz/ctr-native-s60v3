#ifndef PC_ERRNO
#define PC_ERRNO
extern int c_errno;
#define errno c_errno
#define ENOENT 2
#define EEXIST 17
#endif
