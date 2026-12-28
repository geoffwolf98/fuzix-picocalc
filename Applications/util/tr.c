/* tr: change, delete or squeeze characters */
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <ctype.h>

#define BLOCK	1024
#define MOST	1024		/* characters in a set, a repeated one counts each time */

static unsigned char in[BLOCK], out[BLOCK];
static unsigned char map[256], gone[256], once[256];
static int outs;

struct set {
	unsigned char c[MOST];
	int n;
	int fill;		/* where a [x*] is, which gets as many as are missing */
};
static struct set one, two;

static void say(const char *s)
{
	write(2, "tr: ", 4);
	write(2, s, strlen(s));
	write(2, "\n", 1);
	exit(1);
}

static void flush(void)
{
	int n, at = 0;

	while (at < outs) {
		n = write(1, out + at, outs - at);
		if (n <= 0)
			say("can not write");
		at += n;
	}
	outs = 0;
}

static void add(struct set *s, int c)
{
	if (s->n == MOST)
		say("too many characters");
	s->c[s->n++] = c;
}

/* One character, that may be written with a backslash */
static int get(const char **pp)
{
	static const char names[] = "abfnrtv", are[] = "\a\b\f\n\r\t\v";
	const char *p = *pp, *q;
	int c = (unsigned char)*p++, i;

	if (c == '\\' && *p) {
		c = (unsigned char)*p++;
		if (c >= '0' && c <= '7') {
			c -= '0';
			for (i = 0; i < 2 && *p >= '0' && *p <= '7' && c < 32; i++)
				c = c * 8 + *p++ - '0';
		} else if ((q = strchr(names, c)) != NULL)
			c = are[q - names];
	}
	*pp = p;
	return c;
}

static int in_class(const char *name, int n, int c)
{
#define IS(x, f) if (n == sizeof(x) - 1 && !memcmp(name, x, n)) return c < 128 && f
	IS("alpha", isalpha(c));
	IS("digit", isdigit(c));
	IS("alnum", isalnum(c));
	IS("upper", isupper(c));
	IS("lower", islower(c));
	IS("space", isspace(c));
	IS("blank", (c == ' ' || c == '\t'));
	IS("punct", ispunct(c));
	IS("print", (c >= 32 && c < 127));
	IS("graph", (c > 32 && c < 127));
	IS("cntrl", (c < 32 || c == 127));
	IS("xdigit", isxdigit(c));
	say("no such class");
	return 0;
}

static void read_set(struct set *s, const char *p)
{
	const char *q, *r;
	int c, last;
	long n;

	s->fill = -1;
	while (*p) {
		if (p[0] == '[' && p[1] == ':' && (q = strstr(p + 2, ":]")) != NULL) {
			for (c = 0; c < 256; c++)
				if (in_class(p + 2, q - p - 2, c))
					add(s, c);
			p = q + 2;
			continue;
		}
		if (p[0] == '[' && p[1]) {
			/* [x*5] is xxxxx, and [x*] as many as it needs */
			q = p + 1;
			c = get(&q);
			if (*q == '*' && s == &two) {
				n = strtol(q + 1, (char **)&r, q[1] == '0' ? 8 : 10);
				if (*r == ']') {
					if (n == 0) {
						s->fill = s->n;
						add(s, c);
					}
					while (n-- > 0)
						add(s, c);
					p = r + 1;
					continue;
				}
			}
		}
		c = get(&p);
		if (p[0] == '-' && p[1]) {
			p++;
			last = get(&p);
			if (last < c)
				say("a range that goes down");
			while (c <= last)
				add(s, c++);
		} else
			add(s, c);
	}
}

int main(int argc, char *argv[])
{
	static const char usage[] = "usage: tr [-cds] string1 [string2]";
	unsigned char other = 0, del = 0, squeeze = 0;
	int i, c, n, last = -1;
	char *p;

	for (argv++; *argv && **argv == '-' && (*argv)[1]; argv++) {
		if (!strcmp(*argv, "--")) {
			argv++;
			break;
		}
		for (p = *argv + 1; *p; p++) {
			if (*p == 'c' || *p == 'C')
				other = 1;
			else if (*p == 'd')
				del = 1;
			else if (*p == 's')
				squeeze = 1;
			else
				say(usage);
		}
	}
	if (!argv[0] || (argv[1] && argv[2]) || (!argv[1] && !del && !squeeze) || (argv[1] && del && !squeeze))
		say(usage);

	read_set(&one, argv[0]);
	if (other) {
		for (i = 0; i < one.n; i++)
			gone[one.c[i]] = 1;
		one.n = 0;
		for (c = 0; c < 256; c++)
			if (!gone[c])
				add(&one, c);
		memset(gone, 0, sizeof(gone));
	}
	for (c = 0; c < 256; c++)
		map[c] = c;
	if (argv[1]) {
		read_set(&two, argv[1]);
		if (two.n == 0 && !del)
			say("string2 is empty");
		if (two.fill >= 0 && one.n > two.n) {
			n = one.n - two.n;
			memmove(two.c + two.fill + n, two.c + two.fill, two.n - two.fill);
			memset(two.c + two.fill, two.c[two.fill + n], n);
			two.n += n;
		}
		if (!del)
			for (i = 0; i < one.n; i++)
				map[one.c[i]] = two.c[i < two.n ? i : two.n - 1];
	}
	if (del)
		for (i = 0; i < one.n; i++)
			gone[one.c[i]] = 1;
	if (squeeze) {
		struct set *s = argv[1] ? &two : &one;
		for (i = 0; i < s->n; i++)
			once[s->c[i]] = 1;
	}

	while ((n = read(0, in, BLOCK)) > 0) {
		for (i = 0; i < n; i++) {
			c = in[i];
			if (gone[c])
				continue;
			c = map[c];
			if (c == last && once[c])
				continue;
			last = c;
			out[outs++] = c;
			if (outs == BLOCK)
				flush();
		}
		/* A key pressed is a line to see */
		if (n < BLOCK)
			flush();
	}
	flush();
	if (n < 0)
		say("can not read");
	return 0;
}
