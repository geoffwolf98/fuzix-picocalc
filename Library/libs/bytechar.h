/* For the code from musl: a character is one byte, and only ASCII has classes and cases */
#ifndef __BYTECHAR_H
#define __BYTECHAR_H

#define MB_LEN_MAX 1
typedef char byte_state;
#define mbstate_t byte_state
#define wchar_t int
#define mbtowc byte_get

int byte_get(int *c, const char *s, size_t n);
int byte_ctype(const char *name);	/* alnum is 1, and so on. 0 for no such class */
int byte_isctype(int c, int class);
int byte_tolower(int c);
int byte_toupper(int c);
#endif
