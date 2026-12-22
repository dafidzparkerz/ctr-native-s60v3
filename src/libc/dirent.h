#ifndef PC_DIRENT
#define PC_DIRENT
struct dirent { char d_name[256]; }; typedef struct CDir DIR;
#define opendir c_opendir
#define readdir c_readdir
#define closedir c_closedir
DIR *c_opendir(const char *); struct dirent *c_readdir(DIR *); int c_closedir(DIR *);
#endif
