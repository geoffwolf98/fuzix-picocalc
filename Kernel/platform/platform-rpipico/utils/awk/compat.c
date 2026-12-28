/* What awk.c gets from BusyBox, written again for FUZIX */
#include <math.h>
#include "libbb.h"

struct globals *ptr_to_globals;

static void say(const char *s, va_list ap)
{
	fflush(stdout);
	fputs("awk: ", stderr);
	vfprintf(stderr, s, ap);
	fputc('\n', stderr);
}

void awk_error(const char *s, ...)
{
	va_list ap;
	va_start(ap, s);
	say(s, ap);
	va_end(ap);
}

void awk_die(const char *s, ...)
{
	va_list ap;
	va_start(ap, s);
	say(s, ap);
	va_end(ap);
	exit(2);
}

void bb_show_usage(void)
{
	fputs("usage: awk [-F sep] [-v var=value] program | -f file [file...]\n", stderr);
	exit(2);
}

void bb_die_memory_exhausted(void)
{
	awk_die("out of memory");
}

/*
 * awk has 12 kB of stack (the Makefile says so), from __bss_end up. When there is no
 * other memory left, malloc gets the low end of it, as far as the stack is not
 * near. So either of them can have most of it.
 */
#ifdef __arm__
#include "../../../../../Library/libs/libmalloc.h"

#define STACK_SPARE 1500	/* for what the library needs */
#define FOR_MALLOC 8000		/* not more than this */
extern char __bss_end[];
#define STACK_START ((char *)(((unsigned long)__bss_end + 7) & ~7UL))
static char *stack_end;

int awk_stack_low(void)
{
	if (!stack_end)
		stack_end = STACK_START;
	return (char *)__builtin_frame_address(0) < stack_end + STACK_SPARE;
}

static int more_memory(size_t n)
{
	struct memh *m;
	char *sp = __builtin_frame_address(0);

	if (!stack_end)
		stack_end = STACK_START;
	m = (struct memh *)stack_end;
	n = (n + sizeof(*m) + 255) & ~255;
	if (n > FOR_MALLOC || stack_end + n > STACK_START + FOR_MALLOC
	 || stack_end + n + STACK_SPARE + 500 > sp)
		return 0;
	stack_end += n;
	m->size = n / sizeof(*m);
	free(m + 1);
	return 1;
}
#else
int awk_stack_low(void)
{
	return 0;
}
# define more_memory(n) 0
#endif

static void *get(void *p, size_t n)
{
	void *r;

	if (!n)
		n = 1;
	do
		r = p ? realloc(p, n) : malloc(n);
	while (!r && more_memory(n));
	return r;
}

static void *got(void *p)
{
	if (!p)
		bb_die_memory_exhausted();
	return p;
}

void *xrealloc(void *p, size_t n)
{
	return got(get(p, n));
}

void *xzalloc(size_t n)
{
	return memset(got(get(NULL, n)), 0, n);
}

char *xstrdup(const char *s)
{
	return s ? strcpy(got(get(NULL, strlen(s) + 1)), s) : NULL;
}

char *xstrndup(const char *s, size_t n)
{
	size_t len = 0;
	char *r;

	while (len < n && s[len])
		len++;
	r = memcpy(got(get(NULL, len + 1)), s, len);
	r[len] = 0;
	return r;
}

char *xasprintf(const char *f, ...)
{
	va_list ap;
	size_t size = 64;
	char *r;
	int n;

	for (;;) {
		r = got(get(NULL, size));
		va_start(ap, f);
		n = vsnprintf(r, size, f, ap);
		va_end(ap);
		if (n >= 0 && n < size)
			return r;
		free(r);
		size = n < 0 ? size * 2 : n + 1;
	}
}

FILE *xfopen(const char *name, const char *mode)
{
	FILE *f = fopen(name, mode);
	if (!f)
		awk_die("can't open '%s': %s", name, strerror(errno));
	return f;
}

FILE *xfopen_stdin(const char *name)
{
	return strcmp(name, "-") ? xfopen(name, "r") : stdin;
}

int xopen_stdin(const char *name)
{
	int fd = strcmp(name, "-") ? open(name, O_RDONLY) : 0;
	if (fd == -1)
		awk_die("can't open '%s': %s", name, strerror(errno));
	return fd;
}

/* All of a file, with a 0 after it */
void *xmalloc_read(int fd, size_t *size)
{
	size_t n = 0;
	char *r = NULL;
	int got_now;

	do {
		r = xrealloc(r, n + 513);
		got_now = read(fd, r + n, 512);
		if (got_now < 0) {
			free(r);
			return NULL;
		}
		n += got_now;
	} while (got_now);
	r[n] = 0;
	if (size)
		*size = n;
	return r;
}

char *skip_whitespace(const char *s)
{
	while (*s == ' ' || (unsigned char)(*s - 9) <= 4)
		s++;
	return (char *)s;
}

/* After a backslash. If it isn't one of these, *p stays where it is. */
char bb_process_escape_sequence(const char **p)
{
	static const char from[] = "abfnrtv\\", to[] = "\a\b\f\n\r\t\v\\";
	const char *s = *p, *q;
	unsigned n = 0;
	int i;

	if (*s == 'x') {
		for (i = 1; i < 3 && isxdigit((unsigned char)s[i]); i++)
			n = n * 16 + (isdigit((unsigned char)s[i]) ? s[i] - '0' : (s[i] & 7) + 9);
		if (i == 1)
			return '\\';
		*p = s + i;
		return n;
	}
	for (i = 0; i < 3 && s[i] >= '0' && s[i] <= '7'; i++)
		n = n * 8 + s[i] - '0';
	if (i) {
		*p = s + i;
		return n;
	}
	if (*s && (q = strchr(from, *s)) != NULL) {
		*p = s + 1;
		return to[q - from];
	}
	return '\\';
}

/* For sin and cos in the library, in place of its own that needs 3 kB more.
   As good as that up to about a million, and it gets worse from there. */
int __rem_pio2(double x, double *y)
{
	static const double p1 = 1.57079632673412561417e+00,	/* the first 33 bits */
		p2 = 6.07710050630396597660e-11,		/* the next 33 */
		p3 = 2.02226624879595063154e-21;
	double n = floor(x * 6.36619772367581382433e-01 + 0.5), r, w;

	if (!(n > -1e9 && n < 1e9)) {
		y[0] = y[1] = 0;
		return 0;
	}
	r = x - n * p1;
	w = n * p2;
	y[0] = r - w;
	w = n * p3 - ((r - y[0]) - w);
	r = y[0];
	y[0] = r - w;
	y[1] = (r - y[0]) - w;
	return (int)n;
}

char *itoa(int n)
{
	static char b[12];
	sprintf(b, "%d", n);
	return b;
}

char *utoa(unsigned n)
{
	static char b[12];
	sprintf(b, "%u", n);
	return b;
}

char *stpcpy(char *d, const char *s)
{
	return strcpy(d, s) + strlen(s);
}

/* The first character that can't be in a name */
char *endofname(const char *s)
{
	if (*s == '_' || isalpha((unsigned char)*s))
		while (*s == '_' || isalnum((unsigned char)*s))
			s++;
	return (char *)s;
}

static long seconds(const struct tm *t)
{
	long y = t->tm_year + 1900, m = t->tm_mon + 1;

	/* Count years from March, so that a leap day comes last */
	y += (m - 1) / 12;
	m = (m - 1) % 12 + 1;
	if (m <= 2) {
		y--;
		m += 12;
	}
	return ((365 * y + y / 4 - y / 100 + y / 400 + (153 * m - 457) / 5 + t->tm_mday - 719469)
		* 24 + t->tm_hour) * 3600 + t->tm_min * 60L + t->tm_sec;
}

/* The FUZIX library has none */
time_t mktime(struct tm *t)
{
	long s = seconds(t);
	time_t r = s;

	/* What localtime() adds for the time zone */
	return s - (seconds(localtime(&r)) - s);
}

void xregcomp(regex_t *re, const char *s, int flags)
{
	if (regcomp(re, s, flags))
		awk_die("bad regular expression: %s", s);
}

size_t strftime(char *s, size_t max, const char *f, const struct tm *t)
{
	static const char days[] = "Sunday\0   Monday\0   Tuesday\0  Wednesday\0Thursday\0 Friday\0   Saturday";
	static const char months[] = "January\0  February\0 March\0    April\0    May\0      June\0     "
		"July\0     August\0   September\0October\0  November\0 December";
	char b[80];
	const char *a;
	size_t n = 0, len;
	int h = t->tm_hour % 12 ? t->tm_hour % 12 : 12;

	for (; *f; f++) {
		a = b;
		b[0] = *f;
		b[1] = 0;
		if (*f == '%' && f[1]) {
			switch (*++f) {
			case 'a': case 'A':
				a = days + t->tm_wday * 10;
				break;
			case 'b': case 'B': case 'h':
				a = months + t->tm_mon * 10;
				break;
			case 'c': strftime(b, sizeof(b), "%a %b %e %H:%M:%S %Y", t); break;
			case 'd': sprintf(b, "%02d", t->tm_mday); break;
			case 'e': sprintf(b, "%2d", t->tm_mday); break;
			case 'D': case 'x': strftime(b, sizeof(b), "%m/%d/%y", t); break;
			case 'F': strftime(b, sizeof(b), "%Y-%m-%d", t); break;
			case 'H': sprintf(b, "%02d", t->tm_hour); break;
			case 'I': sprintf(b, "%02d", h); break;
			case 'j': sprintf(b, "%03d", t->tm_yday + 1); break;
			case 'm': sprintf(b, "%02d", t->tm_mon + 1); break;
			case 'M': sprintf(b, "%02d", t->tm_min); break;
			case 'n': b[0] = '\n'; break;
			case 'p': a = t->tm_hour < 12 ? "AM" : "PM"; break;
			case 'S': sprintf(b, "%02d", t->tm_sec); break;
			case 't': b[0] = '\t'; break;
			case 'T': case 'X': strftime(b, sizeof(b), "%H:%M:%S", t); break;
			case 'R': strftime(b, sizeof(b), "%H:%M", t); break;
			case 'u': sprintf(b, "%d", t->tm_wday ? t->tm_wday : 7); break;
			case 'w': sprintf(b, "%d", t->tm_wday); break;
			case 'y': sprintf(b, "%02d", t->tm_year % 100); break;
			case 'Y': sprintf(b, "%d", t->tm_year + 1900); break;
			case 'Z': a = "UTC"; break;
			case 'z': a = "+0000"; break;
			case '%': break;
			default: b[1] = *f; b[2] = 0;
			}
		}
		len = strlen(a);
		if ((f[0] == 'a' || f[0] == 'b' || f[0] == 'h') && a != b)
			len = 3;
		if (n + len >= max)
			return 0;
		memcpy(s + n, a, len);
		n += len;
	}
	s[n] = 0;
	return n;
}
