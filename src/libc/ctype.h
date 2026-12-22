#ifndef PC_CTYPE
#define PC_CTYPE
static inline int isalpha(int c){return (c|32)>=97&&(c|32)<=122;}
static inline int isdigit(int c){return c>=48&&c<=57;}
static inline int toupper(int c){return c>=97&&c<=122?c-32:c;}
static inline int tolower(int c){return c>=65&&c<=90?c+32:c;}
#endif
