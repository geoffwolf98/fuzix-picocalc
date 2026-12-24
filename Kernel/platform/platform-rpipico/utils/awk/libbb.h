/* The parts of BusyBox that awk.c uses, on top of the FUZIX library */
#ifndef LIBBB_H
#define LIBBB_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/types.h>
#include <sys/wait.h>

#define ENABLE_FEATURE_AWK_LIBM 1
#define ENABLE_FEATURE_AWK_GNU_EXTENSIONS 1
#define IF_FEATURE_AWK_GNU_EXTENSIONS(...) __VA_ARGS__
#define ENABLE_FEATURE_ALLOW_EXEC 1
#define ENABLE_FEATURE_CLEAN_UP 0
#define ENABLE_LOCALE_SUPPORT 0
#define ENABLE_DESKTOP 0

#define ALWAYS_INLINE inline __attribute__((always_inline))
#define NOINLINE __attribute__((noinline))
#define NORETURN __attribute__((noreturn))
#define UNUSED_PARAM __attribute__((unused))
#define FAST_FUNC
#define ALIGN1
#define ALIGN2 __attribute__((aligned(2)))
#define ALIGN4 __attribute__((aligned(4)))
#define MAIN_EXTERNALLY_VISIBLE
#define TRUE 1
#define FALSE 0
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))
extern char **environ;
typedef int smallint;
typedef unsigned smalluint;

struct globals;
extern struct globals *ptr_to_globals;
#define SET_PTR_TO_GLOBALS(x) (ptr_to_globals = (struct globals *)(x))

#define bb_error_msg awk_error
#define bb_simple_error_msg awk_error
#define bb_error_msg_and_die awk_die
#define bb_perror_msg_and_die awk_die
#define bb_simple_perror_msg_and_die awk_die
void awk_error(const char *s, ...);
void awk_die(const char *s, ...) NORETURN;
void bb_show_usage(void) NORETURN;
void bb_die_memory_exhausted(void) NORETURN;

int awk_stack_low(void);
void *xrealloc(void *p, size_t n);
void *xzalloc(size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);
char *xasprintf(const char *f, ...);
FILE *xfopen(const char *name, const char *mode);
FILE *xfopen_stdin(const char *name);
int xopen_stdin(const char *name);
void *xmalloc_read(int fd, size_t *size);
#define safe_read read
#define fflush_all() fflush(NULL)
#define skip_whitespace awk_skip_whitespace
char *skip_whitespace(const char *s);
char bb_process_escape_sequence(const char **p);
#define strftime awk_strftime
size_t strftime(char *s, size_t max, const char *f, const struct tm *t);

#define mktime awk_mktime
time_t mktime(struct tm *t);
#define itoa awk_itoa
#define utoa awk_utoa
char *itoa(int n);
char *utoa(unsigned n);
#define mempcpy(d, s, n) ((void *)((char *)memcpy(d, s, n) + (n)))
#define stpcpy awk_stpcpy
char *stpcpy(char *d, const char *s);
#define endofname awk_endofname
char *endofname(const char *s);
/* The library gets its own memory for a file: see that there is some */
#define room_for_file() free(xrealloc(NULL, 700))
#define fopen_for_read(name) (room_for_file(), fopen(name, "r"))

#include "xregex.h"
void xregcomp(regex_t *re, const char *s, int flags);

#endif
