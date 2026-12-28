/*
 *	Text to double or float: always the nearest one there is, and of two that are as near
 *	the even one, however many digits there are.
 *
 *	A quick way finds one that is at most a few steps away. Then exact numbers tell if
 *	the text is above or below the middle between it and the next one.
 */
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>
#include <errno.h>

#define WORDS	120		/* 10^1100 with 54 bits more */
#define DIGITS	770		/* the longest middle. After that only: is there anything but zeros? */

struct big {
	int n;
	uint32_t w[WORDS];
};

static void multiply(struct big *b, uint32_t m, uint32_t carry)
{
	uint64_t t;
	int i;

	for (i = 0; i < b->n; i++) {
		t = (uint64_t)b->w[i] * m + carry;
		b->w[i] = t;
		carry = t >> 32;
	}
	if (carry && b->n < WORDS)
		b->w[b->n++] = carry;
}

static void tens(struct big *b, int e)
{
	for (; e >= 9; e -= 9)
		multiply(b, 1000000000, 0);
	for (; e > 0; e--)
		multiply(b, 10, 0);
}

static void twos(struct big *b, int e)
{
	for (; e >= 31; e -= 31)
		multiply(b, 1UL << 31, 0);
	if (e > 0)
		multiply(b, 1UL << e, 0);
}

static int compare(const struct big *a, const struct big *b)
{
	int i;

	if (a->n != b->n)
		return a->n < b->n ? -1 : 1;
	for (i = a->n - 1; i >= 0; i--)
		if (a->w[i] != b->w[i])
			return a->w[i] < b->w[i] ? -1 : 1;
	return 0;
}

/* The digits from p on, times 10^e, against the middle between u and the one after it.
   A float has 23 bits after the first one, a double 52. */
static int middle(const char *p, int e, uint64_t u, int bits)
{
	struct big x, y;
	uint64_t m = u & ((1ULL << bits) - 1);
	int k = u >> bits, n = 0, more = 0;

	if (k)
		m |= 1ULL << bits;
	else
		k = 1;
	k -= bits == 52 ? 1076 : 151;
	m = 2 * m + 1;
	y.n = 2;
	y.w[0] = m;
	y.w[1] = m >> 32;
	if (!y.w[1])
		y.n = 1;

	x.n = 0;
	for (; *p == '.' || (*p >= '0' && *p <= '9'); p++) {
		if (*p == '.')
			continue;
		if (n < DIGITS) {
			multiply(&x, 10, *p - '0');
			n += x.n != 0;
		} else {
			more |= *p != '0';
			e++;
		}
	}
	/* The digits behind the point are in e already */
	if (more) {
		multiply(&x, 10, 1);
		e--;
	}
	tens(e > 0 ? &x : &y, e > 0 ? e : -e);
	twos(k > 0 ? &y : &x, k > 0 ? k : -k);
	return compare(&x, &y);
}

static int hexdigit(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c |= 32;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* Is it this word? In any case */
static int is(const char *p, const char *w)
{
	while (*w)
		if ((*p++ | 32) != *w++)
			return 0;
	return 1;
}

static int exponent(const char **pp, int letter)
{
	const char *q = *pp;
	int neg = 0, n = 0;

	if ((*q | 32) != letter)
		return 0;
	q++;
	if (*q == '-' || *q == '+')
		neg = *q++ == '-';
	if (*q < '0' || *q > '9')
		return 0;
	for (; *q >= '0' && *q <= '9'; q++)
		if (n < 100000)
			n = n * 10 + (*q - '0');
	*pp = q;
	return neg ? -n : n;
}

/* 0x1.8p3: only bits, and those that do not fit are rounded off */
static uint64_t hex(const char **pp, int bits)
{
	const char *p = *pp;
	uint64_t m = 0, half;
	int e = 0, point = 0, d, k, low = bits == 52 ? -1074 : -149;

	for (;; p++) {
		if (*p == '.' && !point) {
			point = 1;
			continue;
		}
		if ((d = hexdigit(*p)) < 0)
			break;
		if (m >> 59) {
			m |= d != 0;
			e += point ? 0 : 4;
		} else {
			m = m * 16 + d;
			e -= point ? 4 : 0;
		}
	}
	e += exponent(&p, 'p');
	*pp = p;
	if (!m)
		return 0;
	while (!(m >> 62)) {
		m <<= 1;
		e--;
	}
	/* Bits that go: all but the ones it has, or more for the smallest numbers */
	k = 62 - bits;
	if (e + k < low)
		k = low - e;
	if (k > 63) {
		errno = ERANGE;
		return 0;
	}
	half = m & ((1ULL << k) - 1);
	m >>= k;
	if (half && !(m >> bits))
		errno = ERANGE;
	if (half > 1ULL << (k - 1) || (half == 1ULL << (k - 1) && (m & 1)))
		m++;
	e += k - low;
	/* The first bit counts one up in the exponent */
	if (e + (m >> (bits + 1)) >= (bits == 52 ? 2046 : 254)) {
		errno = ERANGE;
		return (bits == 52 ? 2047ULL : 255ULL) << bits;
	}
	return ((uint64_t)e << bits) + m;
}

double __strtod(const char *nptr, char **endptr, int bits)
{
	union { double d; uint64_t u; } v;
	union { float f; uint32_t u; } s;
	const char *p = nptr, *start;
	const uint64_t inf = (bits == 52 ? 2047ULL : 255ULL) << bits;
	uint64_t m = 0, u;
	int e = 0, some = 0, point = 0, neg = 0, n, lead = 0, r, all;
	double f;

	while (isspace((unsigned char)*p))
		p++;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	if (is(p, "inf")) {
		p += is(p, "infinity") ? 8 : 3;
		u = inf;
		goto done;
	}
	if (is(p, "nan")) {
		p += 3;
		u = inf | 1ULL << (bits - 1);
		goto done;
	}
	if (*p == '0' && (p[1] | 32) == 'x' && (hexdigit(p[2]) >= 0 || (p[2] == '.' && hexdigit(p[3]) >= 0))) {
		p += 2;
		u = hex(&p, bits);
		goto done;
	}
	start = p;
	all = 0;		/* what has to be added for the digits that m does not have */
	for (;; p++) {
		if (*p == '.' && !point) {
			point = 1;
			continue;
		}
		if (*p < '0' || *p > '9')
			break;
		some = 1;
		e -= point;
		/* 19 digits always fit */
		if (m < 1000000000000000000ULL)
			m = m * 10 + (*p - '0');
		else
			all++;
		if (m)
			lead++;		/* digits from the first one that is not 0 */
	}
	if (!some) {
		if (endptr)
			*endptr = (char *)nptr;
		return 0;
	}
	r = exponent(&p, 'e');
	e += r;
	u = 0;
	if (!m)
		goto done;
	if (lead + e > 310) {
		errno = ERANGE;
		u = inf;
		goto done;
	}
	if (lead + e < -330) {
		errno = ERANGE;
		goto done;
	}
	v.d = m;
	n = e + all;
	/* In steps that are exact */
	while (n) {
		int i = n > 22 ? 22 : n < -22 ? 22 : n < 0 ? -n : n;
		for (f = 1; i; i--, n += n < 0 ? 1 : -1)
			f *= 10;
		v.d = e + all < 0 ? v.d / f : v.d * f;
	}
	if (bits == 52)
		u = v.u;
	else {
		s.f = v.d;
		u = s.u;
	}
	if (u >= inf)
		u = inf - 1;
	/* Up to 15 digits and 10^22 there was only one rounding */
	if (bits != 52 || lead > 15 || e > 22 || e < -22) {
		while (u < inf && ((r = middle(start, e, u, bits)) > 0 || (r == 0 && (u & 1))))
			u++;
		if (r < 0)
			while (u && ((r = middle(start, e, u - 1, bits)) < 0 || (r == 0 && (u & 1))))
				u--;
	}
	if (u >= inf || u >> bits == 0)
		errno = ERANGE;
done:
	if (endptr)
		*endptr = (char *)p;
	if (bits == 52)
		v.u = u;
	else {
		s.u = u;
		v.d = s.f;
	}
	return neg ? -v.d : v.d;
}

double strtod(const char *nptr, char **endptr)
{
	return __strtod(nptr, endptr, 52);
}
