/*
 * sort: sort, merge or check lines.
 *
 * As many lines as fit in LIMIT are sorted in memory. When there are more, each such part
 * goes to a file in /tmp (or $TMPDIR, or -T), and these are merged. Lines that are the
 * same for the keys are then compared as a whole, unless -u or -s says that they are equal.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#ifndef LIMIT
#define LIMIT	(128 * 1024L)
#endif
#define RUNS	8		/* files at a time */
#define KEYS	10
#define END	0x7FFFFFFF

#define BLANKS	1		/* -b, for the start of the key */
#define BLANKS2	2		/* and for its end */
#define DICT	4
#define FOLD	8
#define PRINT	16
#define NUMBER	32
#define REVERSE	64

struct key {
	int field, chr;		/* from here, counted from 0 */
	int field2, chr2;	/* to the end of field2, or if chr2 is not 0 that many of it */
	int flags;
};
static struct key keys[KEYS];
static int nkeys, global;
static int tab = -1;
static char unique, stable, check;

/* A line: how long it is, and then its characters */
struct line {
	uint32_t len;
	char s[4];
};
#define HEAD	4
#define ROOM(len)	((HEAD + (len) + 3) & ~3UL)

/* The lines, from the start, and where each of them is, from the end down */
static char *buf;
static size_t size, used;
static uint32_t count;
#define AT(i)	(((uint32_t *)(buf + size))[-1 - (long)(i)])
#define LINE(at)	((struct line *)(buf + (at)))

static FILE *run[RUNS];
static int runs;
static const char *tmpdir;
static const char *outname;

static void fail(const char *what)
{
	fprintf(stderr, "sort: %s\n", what);
	exit(2);
}

static void failed(const char *name)
{
	fprintf(stderr, "sort: ");
	perror(name);
	exit(2);
}

/* ---- Which of two lines is first ---- */

static int blank(int c)
{
	return c == ' ' || c == '\t';
}

/* Past n fields. With a separator, also past the last separator if last is set */
static const char *skip(const char *p, const char *end, int n, int last)
{
	while (p < end && n-- > 0) {
		if (tab >= 0) {
			while (p < end && (unsigned char)*p != tab)
				p++;
			if (p < end && (n > 0 || last))
				p++;
		} else {
			while (p < end && blank(*p))
				p++;
			while (p < end && !blank(*p))
				p++;
		}
	}
	return p;
}

static const char *forward(const char *p, const char *end, int n, int blanks)
{
	if (blanks)
		while (p < end && blank(*p))
			p++;
	return end - p < n ? end : p + n;
}

static void part(const struct key *k, const struct line *l, const char **from, const char **to)
{
	const char *end = l->s + l->len;

	*from = forward(skip(l->s, end, k->field, 1), end, k->chr, k->flags & BLANKS);
	*to = end;
	if (k->field2 != END) {
		if (k->chr2)
			*to = forward(skip(l->s, end, k->field2, 1), end, k->chr2, k->flags & BLANKS2);
		else
			*to = skip(l->s, end, k->field2 + 1, 0);
	}
	if (*to < *from)
		*to = *from;
}

/* A number of any length: sign, digits before the point and behind it */
struct number {
	int sign;		/* 0 for the number 0 */
	const char *whole, *point, *end;
};

static void number(const char *p, const char *end, struct number *n)
{
	int minus = 0;

	while (p < end && blank(*p))
		p++;
	if (p < end && *p == '-') {
		minus = 1;
		p++;
	}
	while (p < end && *p == '0')
		p++;
	n->whole = p;
	while (p < end && isdigit((unsigned char)*p))
		p++;
	n->point = p;
	if (p < end && *p == '.') {
		p++;
		while (p < end && isdigit((unsigned char)*p))
			p++;
		while (p[-1] == '0')
			p--;
		if (p == n->point + 1)
			p--;
	}
	n->end = p;
	n->sign = n->end == n->whole ? 0 : minus ? -1 : 1;
}

static int by_number(const char *a, const char *ea, const char *b, const char *eb)
{
	struct number x, y;
	long d;
	size_t la, lb;

	number(a, ea, &x);
	number(b, eb, &y);
	if (x.sign != y.sign)
		return x.sign < y.sign ? -1 : 1;
	if (!x.sign)
		return 0;
	d = (x.point - x.whole) - (y.point - y.whole);
	if (!d)
		d = memcmp(x.whole, y.whole, x.point - x.whole);
	if (!d) {
		la = x.end - x.point;
		lb = y.end - y.point;
		d = memcmp(x.point, y.point, la < lb ? la : lb);
		if (!d)
			d = (long)la - (long)lb;
	}
	return d < 0 ? -x.sign : d > 0 ? x.sign : 0;
}

static int counts(int c, int flags)
{
	if (flags & DICT)
		return c < 128 && (blank(c) || isalnum(c));
	return !(flags & PRINT) || (c >= 32 && c < 127);
}

static int by_text(const char *a, const char *ea, const char *b, const char *eb, int flags)
{
	size_t la = ea - a, lb = eb - b;
	int x, y;

	if (!(flags & (DICT | PRINT | FOLD))) {
		x = memcmp(a, b, la < lb ? la : lb);
		return x ? x : la < lb ? -1 : la > lb;
	}
	for (;; a++, b++) {
		while (a < ea && !counts((unsigned char)*a, flags))
			a++;
		while (b < eb && !counts((unsigned char)*b, flags))
			b++;
		if (a >= ea || b >= eb)
			return (a < ea) - (b < eb);
		x = (unsigned char)*a;
		y = (unsigned char)*b;
		if (flags & FOLD) {
			if (x >= 'a' && x <= 'z')
				x -= 32;
			if (y >= 'a' && y <= 'z')
				y -= 32;
		}
		if (x != y)
			return x - y;
	}
}

static int compare(const struct line *a, const struct line *b)
{
	const char *fa, *ta, *fb, *tb;
	const struct key *k;
	int d;

	for (k = keys; k < keys + nkeys; k++) {
		part(k, a, &fa, &ta);
		part(k, b, &fb, &tb);
		if (k->flags & NUMBER)
			d = by_number(fa, ta, fb, tb);
		else
			d = by_text(fa, ta, fb, tb, k->flags);
		if (d)
			return k->flags & REVERSE ? -d : d;
	}
	if (nkeys && (unique || stable))
		return 0;
	d = by_text(a->s, a->s + a->len, b->s, b->s + b->len, 0);
	return global & REVERSE ? -d : d;
}

/* ---- In memory ---- */

/* Merging keeps the order of equal ones. other has room for half of them */
static void msort(uint32_t *a, uint32_t n, uint32_t *other)
{
	uint32_t h = n / 2, i, j, k, t;

	if (n < 8) {
		for (i = 1; i < n; i++) {
			t = a[i];
			for (j = i; j && compare(LINE(a[j - 1]), LINE(t)) > 0; j--)
				a[j] = a[j - 1];
			a[j] = t;
		}
		return;
	}
	msort(a, h, other);
	msort(a + h, n - h, other);
	if (compare(LINE(a[h - 1]), LINE(a[h])) <= 0)
		return;
	memcpy(other, a, h * sizeof(*a));
	for (i = 0, j = h, k = 0; i < h; k++)
		a[k] = j < n && compare(LINE(other[i]), LINE(a[j])) > 0 ? a[j++] : other[i++];
}

static void put(FILE *f, const struct line *l)
{
	fwrite(l->s, 1, l->len, f);
	putc('\n', f);
}

/* All that is in memory, sorted */
static void write_lines(FILE *f)
{
	uint32_t *a = (uint32_t *)(buf + size) - count, i, t, last = 0;

	/* The first one came at the end */
	for (i = 0; i < count / 2; i++) {
		t = a[i];
		a[i] = a[count - 1 - i];
		a[count - 1 - i] = t;
	}
	msort(a, count, a - count / 2 - 1);
	for (i = 0; i < count; i++) {
		if (unique && i && !compare(LINE(last), LINE(a[i])))
			continue;
		last = a[i];
		put(f, LINE(last));
	}
	count = used = 0;
}

/* ---- With files ---- */

static FILE *newfile(void)
{
	static int n;
	char *name = malloc(strlen(tmpdir) + 32);
	FILE *f;
	int fd;

	if (name == NULL)
		fail("no memory");
	sprintf(name, "%s/sort%d.%d", tmpdir, (int)getpid(), n++);
	fd = open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (fd == -1 || (f = fdopen(fd, "w+")) == NULL)
		failed(name);
	/* It is there as long as it is open */
	unlink(name);
	free(name);
	return f;
}

static void finished(FILE *f, const char *name)
{
	if (fflush(f) || ferror(f))
		failed(name);
}

struct reader {
	FILE *f;
	struct line *l;
	size_t room;
};

/* The next line, or 0 at the end */
static int next(struct reader *r)
{
	size_t n = 0;
	struct line *l;
	int c;

	while ((c = getc(r->f)) != EOF && c != '\n') {
		if (r->l == NULL || n == r->room) {
			l = realloc(r->l, HEAD + r->room + 128);
			if (l == NULL)
				fail("no memory");
			r->l = l;
			r->room += 128;
		}
		r->l->s[n++] = c;
	}
	if (c == EOF && ferror(r->f))
		failed("can not read");
	if (c == EOF && n == 0)
		return 0;
	if (r->l == NULL && (r->l = calloc(1, HEAD + (r->room = 128))) == NULL)
		fail("no memory");
	r->l->len = n;
	return 1;
}

/* The lines of all these files, which are sorted. Of equal ones the first file goes first */
static void merge(FILE *out)
{
	struct reader r[RUNS], last;
	struct line *l;
	size_t room;
	int i, best, some = 0;

	memset(r, 0, sizeof(r));
	memset(&last, 0, sizeof(last));
	for (i = 0; i < runs; i++) {
		r[i].f = run[i];
		rewind(run[i]);
		if (!next(&r[i])) {
			fclose(r[i].f);
			r[i].f = NULL;
		}
	}
	for (;;) {
		best = -1;
		for (i = 0; i < runs; i++)
			if (r[i].f && (best < 0 || compare(r[best].l, r[i].l) > 0))
				best = i;
		if (best < 0)
			break;
		if (!unique || !some || compare(last.l, r[best].l)) {
			put(out, r[best].l);
			if (unique) {
				/* Keep it to compare with, and read on in the other one */
				l = last.l;
				room = last.room;
				last = r[best];
				r[best].l = l;
				r[best].room = l ? room : 0;
				some = 1;
			}
		}
		if (!next(&r[best])) {
			fclose(r[best].f);
			r[best].f = NULL;
		}
	}
	for (i = 0; i < runs; i++)
		free(r[i].l);
	free(last.l);
	runs = 0;
}

static void spill(void)
{
	FILE *f;

	if (runs == RUNS) {
		f = newfile();
		merge(f);
		finished(f, tmpdir);
		run[runs++] = f;
	}
	f = newfile();
	write_lines(f);
	finished(f, tmpdir);
	run[runs++] = f;
}

/* Is there room for a line of len, and to sort them all? */
static int fits(size_t len)
{
	return used + ROOM(len) + (count + 1 + (count + 1) / 2 + 2) * sizeof(uint32_t) <= size;
}

static int grow(void)
{
	size_t want = size ? size * 2 : 8192;
	char *p = realloc(buf, want);

	if (p == NULL)
		return 0;
	buf = p;
	memmove(buf + want - count * sizeof(uint32_t), buf + size - count * sizeof(uint32_t), count * sizeof(uint32_t));
	size = want;
	return 1;
}

static void read_lines(FILE *f, const char *name)
{
	size_t len = 0;
	int c;

	for (;;) {
		c = getc(f);
		if (c == EOF && len == 0)
			break;
		while (!fits(len + 1)) {
			if (size < LIMIT && grow())
				continue;
			if (count) {
				/* The start of this one stays */
				size_t at = used;
				spill();
				memmove(buf, buf + at, HEAD + len);
			} else if (!grow())
				fail("no memory");
		}
		if (c != '\n' && c != EOF) {
			LINE(used)->s[len++] = c;
			continue;
		}
		LINE(used)->len = len;
		AT(count) = used;
		count++;
		used += ROOM(len);
		len = 0;
		if (c == EOF)
			break;
	}
	if (ferror(f))
		failed(name);
}

/* ---- Options ---- */

static const char *flags(const char *s, int *f, int end)
{
	for (;; s++) {
		switch (*s) {
		case 'b': *f |= end ? BLANKS2 : BLANKS; break;
		case 'd': *f |= DICT; break;
		case 'f': *f |= FOLD; break;
		case 'i': *f |= PRINT; break;
		case 'n': *f |= NUMBER; break;
		case 'r': *f |= REVERSE; break;
		default: return s;
		}
	}
}

static const char *num(const char *s, int *n)
{
	if (!isdigit((unsigned char)*s))
		fail("a key is a number");
	for (*n = 0; isdigit((unsigned char)*s); s++)
		if (*n < END / 10 - 1)
			*n = *n * 10 + *s - '0';
	return s;
}

static struct key *newkey(void)
{
	struct key *k = keys + nkeys++;

	if (nkeys > KEYS)
		fail("too many keys");
	k->field2 = END;
	return k;
}

/* -k 2.3nr,4.5: both counted from 1 */
static void posix_key(const char *s)
{
	struct key *k = newkey();

	s = num(s, &k->field);
	k->chr = 1;
	if (*s == '.')
		s = num(s + 1, &k->chr);
	if (k->field-- == 0 || k->chr-- == 0)
		fail("a key counts from 1");
	s = flags(s, &k->flags, 0);
	if (*s == ',') {
		s = num(s + 1, &k->field2);
		if (k->field2-- == 0)
			fail("a key counts from 1");
		if (*s == '.')
			s = num(s + 1, &k->chr2);
		s = flags(s, &k->flags, 1);
	}
	if (*s)
		fail("bad key");
}

/* The old way: +1.2nr -3.4, counted from 0, and the end is what comes behind it */
static void old_key(const char *s)
{
	struct key *k = newkey();

	s = num(s, &k->field);
	if (*s == '.')
		s = num(s + 1, &k->chr);
	if (*flags(s, &k->flags, 0))
		fail("bad key");
}

static void old_end(const char *s)
{
	struct key *k = keys + nkeys - 1;

	s = num(s, &k->field2);
	if (*s == '.')
		s = num(s + 1, &k->chr2);
	/* -0 is the first field to its end, as others have it */
	if (!k->chr2 && k->field2)
		k->field2--;
	if (*flags(s, &k->flags, 1))
		fail("bad key");
}

static int check_file(FILE *f, const char *name)
{
	struct reader a, b, t;
	long n = 1;
	int d;

	memset(&a, 0, sizeof(a));
	a.f = f;
	b = a;
	if (next(&a))
		while (next(&b)) {
			n++;
			d = compare(a.l, b.l);
			if (d > 0 || (unique && !d)) {
				fprintf(stderr, "sort: %s:%ld: disorder: %.*s\n", name, n, (int)b.l->len, b.l->s);
				return 1;
			}
			t = a;
			a = b;
			b = t;
		}
	return 0;
}

int main(int argc, char *argv[])
{
	const char *p, *value;
	char **files;
	FILE *f, *out = stdout;
	int i, nfiles = 0, options = 1, was_key = 0;

	tmpdir = getenv("TMPDIR");
	if (tmpdir == NULL || !*tmpdir)
		tmpdir = "/tmp";
	files = argv;
	for (i = 1; i < argc; i++) {
		p = argv[i];
		if (options && *p == '+' && isdigit((unsigned char)p[1])) {
			old_key(p + 1);
			was_key = 1;
			continue;
		}
		if (options && was_key && *p == '-' && isdigit((unsigned char)p[1])) {
			old_end(p + 1);
			was_key = 0;
			continue;
		}
		was_key = 0;
		if (!options || *p != '-' || !p[1]) {
			files[nfiles++] = argv[i];
			continue;
		}
		if (!strcmp(p, "--")) {
			options = 0;
			continue;
		}
		for (p++; *p; p++) {
			switch (*p) {
			case 'b': global |= BLANKS | BLANKS2; continue;
			case 'd': case 'f': case 'i': case 'n': case 'r':
				p = flags(p, &global, 0) - 1;
				if (global & BLANKS)
					global |= BLANKS2;
				continue;
			case 'c': check = 1; continue;
			case 'm': continue;	/* they are in order, so that goes fast */
			case 's': stable = 1; continue;
			case 'u': unique = 1; continue;
			case 'k': case 'o': case 't': case 'T':
				break;
			default:
				fail("usage: sort [-bcdfimnrsu] [-k start[,end]] [-t x] [-o file] [-T dir] [+pos1 [-pos2]] [file...]");
			}
			value = p[1] ? p + 1 : argv[++i];
			if (value == NULL)
				fail("an option needs a value");
			if (*p == 'k')
				posix_key(value);
			else if (*p == 'o')
				outname = value;
			else if (*p == 'T')
				tmpdir = value;
			else {
				if (!*value || value[1])
					fail("the separator is one character");
				tab = (unsigned char)*value;
			}
			break;
		}
	}
	/* What was said for all goes for the keys that say nothing */
	for (i = 0; i < nkeys; i++)
		if (!keys[i].flags)
			keys[i].flags = global;
	if (!nkeys && (global & ~REVERSE))
		newkey()->flags = global;

	if (!nfiles)
		files[nfiles++] = "-";
	if (check && nfiles > 1)
		fail("-c takes one file");
	for (i = 0; i < nfiles; i++) {
		f = stdin;
		if (strcmp(files[i], "-") && (f = fopen(files[i], "r")) == NULL)
			failed(files[i]);
		if (check)
			return check_file(f, files[i]);
		read_lines(f, files[i]);
		if (f != stdin)
			fclose(f);
	}
	if (runs)
		spill();
	/* It may be one of the inputs, so not before here */
	if (outname && (out = fopen(outname, "w")) == NULL)
		failed(outname);
	if (runs) {
		free(buf);
		merge(out);
	} else
		write_lines(out);
	finished(out, outname ? outname : "the output");
	return 0;
}
