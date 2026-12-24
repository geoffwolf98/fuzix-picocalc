/*
 *	Small extended regular expressions: the leftmost, longest match.
 *
 *	The expression becomes a little program. All the ways through it are
 *	followed at the same time, one character after the other, so no
 *	expression can take for ever. It does not say what each (group) matched.
 *
 *	. [a-z] [^a] [[:alpha:]] * + ? {2,3} | ( ) ^ $ \w \W \s \S \< \> \y \B
 */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "xregex.h"

enum { CHAR, ANY, SET, SPLIT, JUMP, BOL, EOL, WBEG, WEND, WEDGE, WNOT, MATCH };

/* Jumps are relative, so that a finished piece can be moved and copied */
struct inst {
	unsigned char op, c;
	short x;
};

#define MAXPROG	3000
#define MAXDEPTH 30

static const char *p;
static regex_t *r;
static int bad, depth;

static void alternatives(void);

static int emit(int op, int c, int x)
{
	struct inst *n;

	if (bad)
		return 0;
	if (r->len >= MAXPROG) {
		bad = 1;
		return 0;
	}
	if (r->len % 16 == 0) {
		n = realloc(r->prog, (r->len + 16) * sizeof(struct inst));
		if (!n) {
			bad = 1;
			return 0;
		}
		r->prog = n;
	}
	n = r->prog + r->len;
	n->op = op;
	n->c = c;
	n->x = x;
	return r->len++;
}

/* Put one in front of all since "at" */
static void insert(int at, int op, int x)
{
	emit(op, 0, x);
	if (bad)
		return;
	memmove(r->prog + at + 1, r->prog + at, (r->len - 1 - at) * sizeof(struct inst));
	r->prog[at].op = op;
	r->prog[at].c = 0;
	r->prog[at].x = x;
}

static unsigned char *new_set(void)
{
	void *n = bad || r->sets > 254 ? NULL : realloc(r->set, (r->sets + 1) * 32);

	if (!n) {
		bad = 1;
		return NULL;
	}
	r->set = n;
	emit(SET, r->sets, 0);
	return memset(r->set[r->sets++], 0, 32);
}

#define IN(s, c)	((s)[(c) >> 3] & (1 << ((c) & 7)))
#define ADD(s, c)	((s)[(c) >> 3] |= 1 << ((c) & 7))

static const char class_names[] = "alpha\0digit\0alnum\0space\0upper\0lower\0punct\0"
	"blank\0cntrl\0print\0graph\0xdigit\0";

static int in_class(int n, int c)
{
	switch (n) {
	case 0: return isalpha(c);
	case 1: return isdigit(c);
	case 2: return isalnum(c);
	case 3: return isspace(c);
	case 4: return isupper(c);
	case 5: return islower(c);
	case 6: return ispunct(c);
	case 7: return c == ' ' || c == '\t';
	case 8: return iscntrl(c);
	case 9: return isprint(c);
	case 10: return isgraph(c);
	case 11: return isxdigit(c);
	}
	return c == '_' || isalnum(c);
}

static void add_class(unsigned char *s, int n, int not)
{
	int c;
	for (c = 1; c < 128; c++)
		if (!in_class(n, c) == not)
			ADD(s, c);
	if (not)
		memset(s + 16, 0xFF, 16);
}

/* One character inside [ ] */
static int set_char(void)
{
	int c = *(unsigned char *)p++;

	/* [\] is a set with only the backslash */
	if (c == '\\' && *p && (*p != ']' || strchr(p + 1, ']')))
		c = *(unsigned char *)p++;
	return c;
}

static void bracket(void)
{
	unsigned char *s = new_set();
	const char *start, *n;
	int not = 0, c, d;

	if (!s)
		return;
	if (*p == '^') {
		not = 1;
		p++;
	}
	start = p;
	while (*p != ']' || p == start) {
		if (!*p) {
			bad = 1;
			return;
		}
		if (*p == '[' && p[1] == ':' && strstr(p + 2, ":]")) {
			p += 2;
			for (c = 0, n = class_names; *n; n += strlen(n) + 1, c++) {
				d = strlen(n);
				if (!strncmp(p, n, d) && p[d] == ':' && p[d + 1] == ']')
					break;
			}
			if (!*n) {
				bad = 1;
				return;
			}
			add_class(s, c, 0);
			p += d + 2;
			continue;
		}
		c = d = set_char();
		if (*p == '-' && p[1] && p[1] != ']') {
			p++;
			d = set_char();
			if (d < c) {
				bad = 1;
				return;
			}
		}
		for (; c <= d; c++)
			ADD(s, c);
	}
	p++;
	if (r->icase)
		for (c = 'a'; c <= 'z'; c++)
			if (IN(s, c) || IN(s, c - 32)) {
				ADD(s, c);
				ADD(s, c - 32);
			}
	if (not) {
		for (c = 0; c < 32; c++)
			s[c] = ~s[c];
		s[0] &= ~1;
	}
}

static void atom(void)
{
	static const char special[] = "wWsS<>yB";
	const char *q;
	int c = *(unsigned char *)p++;

	switch (c) {
	case '(':
		if (*p == ')') {
			p++;
			return;
		}
		if (++depth > MAXDEPTH)
			bad = 1;
		else
			alternatives();
		depth--;
		if (*p == ')')
			p++;
		else
			bad = 1;
		return;
	case '.':
		emit(ANY, 0, 0);
		return;
	case '[':
		bracket();
		return;
	case '^':
		emit(BOL, 0, 0);
		return;
	case '$':
		emit(EOL, 0, 0);
		return;
	case '\\':
		if (!*p)
			break;
		c = *(unsigned char *)p++;
		q = strchr(special, c);
		if (!q)
			break;
		c = q - special;
		if (c < 4) {
			unsigned char *s = new_set();
			if (s)
				add_class(s, c < 2 ? 99 : 3, c & 1);
		} else
			emit(WBEG + c - 4, 0, 0);
		return;
	}
	emit(CHAR, r->icase ? tolower(c) : c, 0);
}

/* {n} {n,} {n,m}. Anything else that starts with { is only text. */
static int interval(int *min, int *max)
{
	const char *q = p + 1;

	if (*p != '{' || !isdigit((unsigned char)*q))
		return 0;
	*min = *max = strtol(q, (char **)&q, 10);
	if (*q == ',') {
		q++;
		*max = -1;
		if (isdigit((unsigned char)*q))
			*max = strtol(q, (char **)&q, 10);
	}
	if (*q != '}')
		return 0;
	if (*min > 255 || *max > 255 || (*max >= 0 && *max < *min))
		bad = 1;
	p = q + 1;
	return 1;
}

static void star(int at)
{
	int n = r->len - at;
	insert(at, SPLIT, n + 2);
	emit(JUMP, 0, -(n + 1));
}

static void repeat(void)
{
	struct inst *copy;
	int at = r->len, min, max, i, j, n, a;

	atom();
	while (!bad) {
		n = r->len - at;
		if (*p == '*') {
			star(at);
			p++;
		} else if (*p == '+') {
			emit(SPLIT, 0, -n);
			p++;
		} else if (*p == '?') {
			insert(at, SPLIT, n + 1);
			p++;
		} else {
			if (!interval(&min, &max) || bad)
				return;
			copy = malloc((n + 1) * sizeof(struct inst));
			if (!copy) {
				bad = 1;
				return;
			}
			memcpy(copy, r->prog + at, n * sizeof(struct inst));
			r->len = at;
			for (i = 0; !bad && (i < min || i < max || max < 0); i++) {
				a = r->len;
				for (j = 0; j < n; j++)
					emit(copy[j].op, copy[j].c, copy[j].x);
				if (i < min)
					continue;
				if (max < 0) {
					star(a);
					break;
				}
				insert(a, SPLIT, n + 1);
			}
			free(copy);
		}
	}
}

static void alternatives(void)
{
	int at = r->len, end;

	while (*p && *p != '|' && (*p != ')' || !depth) && !bad)
		repeat();
	if (*p == '|' && !bad) {
		p++;
		insert(at, SPLIT, r->len - at + 2);
		end = emit(JUMP, 0, 0);
		alternatives();
		if (!bad)
			r->prog[end].x = r->len - end;
	}
}

static int is_word(int c)
{
	return c && in_class(99, c);
}

/* Go on from pc without taking a character. Returns 1 at the end. */
static int follow(regex_t *re, unsigned short *list, int *n, int pc, int before, int after, int bol)
{
	unsigned short *mark = re->work + 2 * re->len;
	int found = 0, ok, a, b;

	for (;;) {
		struct inst *i = re->prog + pc;
		if (mark[pc] == re->gen)
			return found;
		mark[pc] = re->gen;
		a = is_word(before);
		b = is_word(after);
		switch (i->op) {
		case SPLIT:
			found |= follow(re, list, n, pc + 1, before, after, bol);
			/* and the other way */
		case JUMP:
			pc += i->x;
			continue;
		case BOL: ok = bol; break;
		case EOL: ok = !after; break;
		case WBEG: ok = !a && b; break;
		case WEND: ok = a && !b; break;
		case WEDGE: ok = a != b; break;
		case WNOT: ok = a == b; break;
		case MATCH: return 1;
		default:
			list[(*n)++] = pc;
			return found;
		}
		if (!ok)
			return found;
		pc++;
	}
}

static void next_gen(regex_t *re)
{
	if (!++re->gen) {
		memset(re->work + 2 * re->len, 0, re->len * sizeof(short));
		re->gen = 1;
	}
}

/* Which characters can a match start with? Marks are used as for a match. */
static void find_first(regex_t *re, int pc)
{
	unsigned short *mark = re->work + 2 * re->len;
	int c;

	for (;; pc++) {
		struct inst *i = re->prog + pc;
		if (mark[pc] == re->gen)
			return;
		mark[pc] = re->gen;
		switch (i->op) {
		case SPLIT:
			find_first(re, pc + 1);
		case JUMP:
			pc += i->x - 1;
			break;
		case CHAR:
			ADD(re->first, i->c);
			if (re->icase)
				ADD(re->first, toupper(i->c));
			return;
		case SET:
			for (c = 0; c < 32; c++)
				re->first[c] |= re->set[i->c][c];
			return;
		case ANY:
		case MATCH:
			re->any = 1;
			return;
		}
	}
}

int regcomp(regex_t *re, const char *s, int flags)
{
	memset(re, 0, sizeof(*re));
	re->icase = !!(flags & REG_ICASE);
	r = re;
	p = s;
	bad = depth = 0;
	alternatives();
	emit(MATCH, 0, 0);
	if (!bad)
		re->work = calloc(3 * re->len, sizeof(short));
	if (!re->work) {
		regfree(re);
		return 1;
	}
	re->gen = 1;
	find_first(re, 0);
	return 0;
}

void regfree(regex_t *re)
{
	free(re->prog);
	free(re->set);
	free(re->work);
	memset(re, 0, sizeof(*re));
}

int regexec(const regex_t *cre, const char *string, int nm, regmatch_t *m, int flags)
{
	regex_t *re = (regex_t *)cre;
	const unsigned char *str = (const unsigned char *)string, *s, *start;
	unsigned short *now, *next, *t;
	int n, k, j, end, c;

	for (start = str;; start++) {
		if (!re->any) {
			while (*start && !IN(re->first, *start))
				start++;
			if (!*start)
				return REG_NOMATCH;
		}
		now = re->work;
		next = now + re->len;
		n = 0;
		next_gen(re);
		end = -1;
		/* With REG_NOTBOL there is something before the string */
		c = start > str || (flags & REG_NOTBOL) ? start[-1] : 0;
		if (follow(re, now, &n, 0, c, *start, start == str && !(flags & REG_NOTBOL)))
			end = start - str;
		for (s = start; n && *s; s++) {
			next_gen(re);
			c = re->icase ? tolower(*s) : *s;
			for (j = k = 0; j < n; j++) {
				struct inst *i = re->prog + now[j];
				if (i->op == CHAR ? i->c == c :
				    i->op == ANY || IN(re->set[i->c], *s))
					if (follow(re, next, &k, now[j] + 1, *s, s[1], 0))
						end = s + 1 - str;
			}
			t = now;
			now = next;
			next = t;
			n = k;
			/* Only a yes or no is wanted */
			if (end >= 0 && !nm)
				return 0;
		}
		if (end >= 0) {
			for (j = 0; j < nm; j++)
				m[j].rm_so = m[j].rm_eo = -1;
			if (nm) {
				m[0].rm_so = start - str;
				m[0].rm_eo = end;
			}
			return 0;
		}
		if (!*start || re->prog[0].op == BOL)
			return REG_NOMATCH;
	}
}
