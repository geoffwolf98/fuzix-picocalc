/* What Lua expects of a system and FUZIX does not have. Its sources are as they came. */
#ifndef PORT_H
#define PORT_H
#include <stdio.h>
#include <limits.h>
#include <locale.h>
#include <time.h>
#include <unistd.h>

#ifndef LLONG_MAX
#define LLONG_MAX	0x7fffffffffffffffLL
#define LLONG_MIN	(-LLONG_MAX - 1)
#define ULLONG_MAX	0xffffffffffffffffULL
#endif
#ifndef L_tmpnam
#define L_tmpnam	32
#endif
#ifndef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC	100
#endif

/* The library's has no long long. Lua asks for one thing at a time. */
extern int lua_snprintf(char *to, size_t size, const char *f, ...);
#define snprintf	lua_snprintf
#define sprintf(to, ...) lua_snprintf(to, 512, __VA_ARGS__)

/* Hexadecimal ones too */
#include <stdlib.h>
extern double lua_strtod(const char *s, char **end);
#define strtod lua_strtod

#undef freopen
#define freopen(f, m, s) __fopen((f), -1, (s), (m))

#define l_popen(L, c, m)	(fflush(NULL), popen(c, m))
#define l_pclose(L, f)		pclose(f)
#define lua_stdin_is_tty()	isatty(0)
extern size_t lua_strftime(char *to, size_t size, const char *f, const struct tm *t);
extern time_t lua_mktime(struct tm *t);
#define strftime lua_strftime
#define mktime lua_mktime

/* A program has 4 kB of stack, port.c adds to it. Lua gives up in time. */
#define LUAI_MAXCCALLS	110
#endif
