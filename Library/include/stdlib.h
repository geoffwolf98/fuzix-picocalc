#ifndef __STDLIB_H
#define __STDLIB_H
#ifndef __TYPES_H
#include <types.h>
#endif
#include <malloc.h>
#include <syscalls.h>

/* Don't overwrite user definitions of NULL */
#ifndef NULL
#define NULL (0)
#endif

/* Returned by `div' */
typedef struct {
	int	quot;		/* Quotient */
	int	rem;		/* Remainder */
} div_t;

/* Returned by `ldiv' */
typedef struct {
	long int quot;		/* Quotient */
	long int rem;		/* Remainder */
} ldiv_t;

#ifdef __SIZEOF_LONG_LONG__
typedef struct {
	long long int quot;
	long long int rem;
} lldiv_t;
#endif

/* Not for FUZIX's own cc: it has no functions that return a struct */
#ifdef __GNUC__
extern div_t div(int __a, int __b);
extern ldiv_t ldiv(long __a, long __b);
#ifdef __SIZEOF_LONG_LONG__
extern lldiv_t lldiv(long long __a, long long __b);
#endif
#endif
#ifdef __SIZEOF_LONG_LONG__
extern long long llabs(long long __a);
extern long long atoll(const char *__nptr);
#endif

extern int mblen(const char *__s, size_t __n);

/* The same names as in the compiler's stddef.h */
#ifdef __WCHAR_TYPE__
#ifndef _WCHAR_T
#define _WCHAR_T
typedef __WCHAR_TYPE__ wchar_t;
#endif
#define MB_CUR_MAX	1
extern int mbtowc(wchar_t *__to, const char *__s, size_t __n);
extern int wctomb(char *__to, wchar_t __c);
extern size_t mbstowcs(wchar_t *__to, const char *__s, size_t __n);
extern size_t wcstombs(char *__to, const wchar_t *__s, size_t __n);
#endif

/* For program termination */
#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0

#ifdef __GNUC__
extern void exit(int __status) __attribute__((noreturn));
#else
extern void exit(int __status);
#endif
extern void abort(void);


#define RAND_MAX	32767

extern int rand(void);
extern void srand(unsigned int __seed);
extern int rand_r(unsigned int *__seed);
/* 0 to 2147483647 */
extern long random(void);
extern void srandom(unsigned int __seed);

/* BSD */
extern const char *getprogname(void);
extern void setprogname(const char *__name);

/* FIXME: the *toa formats are not standard so belong in a fuzix namespace */
/* FIXME: untangle all our excessive ultoa etc variants */
extern char *ultoa(unsigned long __value, char *__strP, int __radix);
extern char *ltoa(long __value, char *__strP, int __radix);

extern int atoi(const char *__nptr);
extern long atol(const char *__nptr);
extern double atof(const char *__nptr);

extern int abs(int __i);
extern long labs(long __i);
extern const char *_itoa(int __value);
extern const char *_uitoa(unsigned int __value);
extern const char *_ltoa(long __value);
extern const char *_ultoa(unsigned long __value);

extern char *__ultostr_r(char buf[34], unsigned long value, int __radix);
extern char *__ltostr_r(char buf[34], long __value, int __radix);

extern long strtol(const char *__nptr, char **__endptr, int __base);
extern unsigned long strtoul(const char *__nptr,
				   char **__endptr, int __base);

extern int mkstemp(char *__template);
extern int mkstemps(char *__template, int __suffix);
extern char *mkdtemp(char *__template);

#ifndef __HAS_NO_DOUBLES__
#ifdef __SIZEOF_LONG_LONG__
extern long long strtoll(const char *__nptr, char **__endptr, int __base);
extern unsigned long long strtoull(const char *__nptr, char **__endptr, int __base);
#endif

extern double strtod(const char *__nptr, char **__endptr);
extern float strtof(const char *__nptr, char **__endptr);
#endif

extern char **environ;
extern char *getenv(const char *__name);
extern int putenv(char *__name);
extern int setenv(const char *__name, const char *__value, int __overwrite);
extern int unsetenv(const char *__name);
extern int clearenv(void);

/* FIXME: atexit_t doesn't appear to be a standard type so should __atexit_t ?? */
typedef void (*atexit_t)(void);
extern int atexit(atexit_t __function);

extern char *crypt(char *__key, char *__salt);

typedef int (*cmp_func_t)(const void *__a, const void *__b);

extern int _bsearch;
extern void *bsearch(void *__key, void *__base, size_t __num, size_t __size, cmp_func_t __cmp);
extern void *lfind(void *__key, void *__base, size_t *__num, size_t __size, cmp_func_t __cmp);
extern void *lsearch(void *__key, void *__base, size_t *__num, size_t __size, cmp_func_t __cmp);
extern void *_qbuf;
extern void qsort(void *__base, size_t __num, size_t __size, cmp_func_t __cmp);

#define mb_len(a,b)	strnlen(a,b)

#include <getopt.h>

extern char *getpass(char *__prompt);

extern int _argc;
extern char **_argv;

extern int getloadavg(unsigned int __loadavg[], int __nelem);

extern long a64l(const char *__str64);
extern char *l64a(long __value);

extern double drand48(void);
extern double erand48(unsigned short __xsubi[3]);
extern long jrand48(unsigned short __xsubi[3]);
extern void lcong48(unsigned short __param[7]);
extern long lrand48(void);
extern long mrand48(void);
extern long nrand48(unsigned short __xsubi[3]);
extern unsigned short *seed48(unsigned short __seed16v[3]);
extern void srand48(long __sedval);

#endif /* __STDLIB_H */
