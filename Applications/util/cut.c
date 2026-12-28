/* cut: columns or fields of each line, which can be of any length */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MOST	64		/* ranges in a list */
#define FAR	0x7FFFFFFFL

static struct range {
	long from, to;
} list[MOST];
static int ranges;

static char mode;		/* c or f */
static char delim = '\t';
static char only;		/* -s: no lines without a delimiter */
static char together;		/* -i: several delimiters count as one */
static int status;

static char *first;		/* the first field, until it is known if there are more */
static size_t room;

static void fail(const char *what)
{
	fprintf(stderr, "cut: %s\n", what);
	exit(1);
}

static void usage(void)
{
	fail("usage: cut -c list | -f list [-d x] [-i] [-s] [file...]");
}

static long number(const char **s, long none)
{
	long n = 0;

	if (!isdigit((unsigned char)**s))
		return none;
	while (isdigit((unsigned char)**s)) {
		if (n < FAR / 10 - 1)
			n = n * 10 + **s - '0';
		++*s;
	}
	if (n == 0)
		fail("the first one is 1");
	return n;
}

static void getlist(const char *s)
{
	struct range *r;

	ranges = 0;
	do {
		if (ranges == MOST)
			fail("the list is too long");
		r = list + ranges++;
		if (!isdigit((unsigned char)*s) && !(*s == '-' && isdigit((unsigned char)s[1])))
			fail("bad list");
		r->from = number(&s, 1);
		r->to = r->from;
		if (*s == '-') {
			s++;
			r->to = number(&s, FAR);
		}
		if (r->from > r->to)
			fail("a range that goes down");
	} while (*s++ == ',');
	if (s[-1])
		fail("bad list");
}

static int wanted(long n)
{
	int i;

	for (i = 0; i < ranges; i++)
		if (n >= list[i].from && n <= list[i].to)
			return 1;
	return 0;
}

static void columns(FILE *f)
{
	long n = 0;
	int c, in = 0;

	while ((c = getc(f)) != EOF) {
		in = c != '\n';
		if (!in) {
			putchar(c);
			n = 0;
		} else if (wanted(++n))
			putchar(c);
	}
	if (in)
		putchar('\n');
}

static void fields(FILE *f)
{
	size_t len;
	long n;
	int c, want, some;
	char *p;

	while ((c = getc(f)) != EOF) {
		for (len = 0; c != '\n' && c != EOF && c != (unsigned char)delim; c = getc(f)) {
			if (len == room) {
				p = realloc(first, room + 256);
				if (p == NULL)
					fail("no memory");
				first = p;
				room += 256;
			}
			first[len++] = c;
		}
		n = 1;
		some = 0;
		want = c == (unsigned char)delim ? wanted(1) : !only;
		if (want) {
			fwrite(first, 1, len, stdout);
			some = 1;
		} else if (c != (unsigned char)delim)
			continue;
		while (c != '\n' && c != EOF) {
			if (c != (unsigned char)delim) {
				if (want)
					putchar(c);
				c = getc(f);
				continue;
			}
			do
				c = getc(f);
			while (together && c == (unsigned char)delim);
			want = wanted(++n);
			if (want && some++)
				putchar(delim);
		}
		putchar('\n');
	}
}

static void one(const char *name)
{
	FILE *f = stdin;

	if (strcmp(name, "-") && (f = fopen(name, "r")) == NULL) {
		perror(name);
		status = 1;
		return;
	}
	if (mode == 'f')
		fields(f);
	else
		columns(f);
	if (ferror(f)) {
		perror(name);
		status = 1;
	}
	if (f != stdin)
		fclose(f);
}

int main(int argc, char *argv[])
{
	char *p, *value;

	for (argv++; *argv && **argv == '-' && (*argv)[1]; argv++) {
		if (!strcmp(*argv, "--")) {
			argv++;
			break;
		}
		for (p = *argv + 1; *p; p++) {
			switch (*p) {
			case 's': only = 1; continue;
			case 'i': together = 1; continue;
			case 'n': continue;
			case 'b': case 'c': case 'f': case 'd': break;
			default: usage();
			}
			/* The value: the rest of this one, or the next one */
			value = p[1] ? p + 1 : *++argv;
			if (value == NULL)
				usage();
			if (*p == 'd')
				delim = *value;
			else {
				if (mode)
					fail("only one list");
				mode = *p == 'f' ? 'f' : 'c';
				getlist(value);
			}
			break;
		}
	}
	if (!mode)
		usage();
	if (*argv == NULL)
		one("-");
	else
		while (*argv)
			one(*argv++);
	fflush(stdout);
	if (ferror(stdout)) {
		perror("cut");
		status = 1;
	}
	return status;
}
