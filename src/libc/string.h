#ifndef PC_STRING_H
#define PC_STRING_H
#include <stddef.h>
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t); void *memset(void *, int, size_t); int memcmp(const void *, const void *, size_t);
#define strlen c_strlen
#define strcmp c_strcmp
#define strncmp c_strncmp
#define strcpy c_strcpy
#define strncpy c_strncpy
#define strcat c_strcat
#define strchr c_strchr
#define strrchr c_strrchr
#define strstr c_strstr
#define memchr c_memchr
size_t c_strlen(const char *); int c_strcmp(const char *, const char *); int c_strncmp(const char *, const char *, size_t); char *c_strcpy(char *, const char *); char *c_strncpy(char *, const char *, size_t);
char *c_strcat(char *, const char *); char *c_strchr(const char *, int); char *c_strrchr(const char *, int); char *c_strstr(const char *, const char *); void *c_memchr(const void *, int, size_t);
#endif
