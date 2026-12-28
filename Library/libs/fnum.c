/*
 *	Print a double as %e, %f, %g or %a (or %E, %G, %A), for vfprintf.c.
 *
 *	The value is made into an exact decimal number, 9 digits to a word, and
 *	then rounded once, so all the digits asked for are right.
 */
#include <stdint.h>
#include <string.h>

#define BASE	1000000000UL
#define INTS	35		/* words before the point: 1.8e308 has 309 digits */
#define FRACS	121		/* and after it: 1074 bits, 9 at a time */
#define WORDS	(INTS + FRACS)
#define MAXPREC	80

static uint32_t ten(int n)
{
	uint32_t r = 1;
	while (n--)
		r *= 10;
	return r;
}

/* The word with the digit for 10^e, and where in the word that digit is */
static int where(int e, int *pos)
{
	int w = INTS - 1;
	while (e < 0) {
		e += 9;
		w++;
	}
	while (e >= 9) {
		e -= 9;
		w--;
	}
	*pos = e;
	return w;
}

static int digit(uint32_t *a, int e)
{
	int pos, w = where(e, &pos);
	if (w < 0 || w >= WORDS)
		return 0;
	return a[w] / ten(pos) % 10;
}

/* The exponent of the first digit that isn't 0 */
static int first(uint32_t *a)
{
	int w = 0, e;
	while (w < WORDS && !a[w])
		w++;
	if (w == WORDS)
		return 0;
	for (e = 8; a[w] < ten(e); e--);
	return (INTS - 1 - w) * 9 + e;
}

/* Keep the digits down to 10^e. A tie goes to the even digit. */
static void rounded(uint32_t *a, int e)
{
	int pos, w, i, next, more = 0;
	uint32_t unit;

	next = digit(a, e - 1);
	w = where(e - 1, &pos);
	if (w < WORDS) {
		more = a[w] % ten(pos) != 0;
		for (i = w + 1; i < WORDS && !more; i++)
			more = a[i] != 0;
	}
	if (next == 5 && !more)
		next += digit(a, e) & 1;
	w = where(e, &pos);
	if (w >= WORDS)
		return;
	for (i = w + 1; i < WORDS; i++)
		a[i] = 0;
	unit = ten(pos);
	a[w] -= a[w] % unit;
	if (next > 5 || (next == 5 && more)) {
		a[w] += unit;
		while (a[w] >= BASE && w > 0) {
			a[w] -= BASE;
			a[--w]++;
		}
	}
}

/* m times 2^e in hex: 0x1.8p+1. It has the first bit in place 52 */
static void hex(uint64_t m, int e, int prec, int alt, char up, char *p)
{
	int d, i;

	*p++ = '0';
	*p++ = 'x' - up;
	while (m && !(m >> 52)) {
		m <<= 1;
		e--;
	}
	e = m ? e + 52 : 0;
	if (prec >= 0 && prec < 13) {
		uint64_t unit = 1ULL << (52 - 4 * prec), over = m & (unit - 1);

		m -= over;
		if (over > unit / 2 || (over == unit / 2 && ((m / unit) & 1)))
			m += unit;
	}
	*p++ = '0' + (int)(m >> 52);
	m &= 0xFFFFFFFFFFFFFULL;
	if (m || prec > 0 || alt)
		*p++ = '.';
	for (i = 0; prec < 0 ? m != 0 : i < prec; i++) {
		d = m >> 48;
		m = m << 4 & 0xFFFFFFFFFFFFFULL;
		*p++ = d < 10 ? '0' + d : 'a' - up + d - 10;
	}
	*p++ = 'p' - up;
	*p++ = e < 0 ? '-' : '+';
	if (e < 0)
		e = -e;
	for (i = 1000; i; i /= 10)
		if (e >= i || i == 1)
			*p++ = '0' + e / i % 10;
	*p = 0;
}

/* alt: with a point also if nothing is behind it, and %g keeps its zeros */
void _fnum(double val, char fmt, int prec, int alt, char *p)
{
	uint32_t a[WORDS], carry;
	union { double d; uint64_t u; } v;
	uint64_t m, t;
	int e, x, i, s, last, isg = 0, sci;
	char big = 0;

	v.d = val;
	if (v.u >> 63)
		*p++ = '-';
	e = (v.u >> 52) & 0x7FF;
	m = v.u & 0xFFFFFFFFFFFFFULL;
	if (e == 0x7FF) {
		strcpy(p, m ? "nan" : "inf");
		if (fmt < 'a')
			for (; *p; p++)
				*p += 'A' - 'a';
		return;
	}
	if (fmt < 'a') {
		big = 1;
		fmt += 'a' - 'A';
	}
	if (prec > MAXPREC)
		prec = MAXPREC;

	/* The value is m times 2^e */
	if (e)
		m |= 0x10000000000000ULL;
	else
		e = 1;
	e -= 1075;
	if (fmt == 'a') {
		hex(m, e, prec, alt, big ? 'a' - 'A' : 0, p);
		return;
	}
	if (prec < 0)
		prec = 6;
	memset(a, 0, sizeof(a));
	a[INTS - 1] = m % BASE;
	a[INTS - 2] = m / BASE;
	last = INTS - 1;
	while (e > 0) {
		s = e > 29 ? 29 : e;
		carry = 0;
		for (i = INTS - 1; i >= 0; i--) {
			if (!a[i] && !carry)
				continue;
			t = ((uint64_t)a[i] << s) + carry;
			carry = t / BASE;
			a[i] = t % BASE;
		}
		e -= s;
	}
	while (e < 0 && m) {
		s = e < -9 ? 9 : -e;
		carry = 0;
		if (last < WORDS - 1)
			last++;
		for (i = INTS - 2; i <= last; i++) {
			uint32_t low = a[i] & ((1UL << s) - 1);
			a[i] = (a[i] >> s) + carry;
			carry = (BASE >> s) * low;
		}
		e += s;
	}

	x = first(a);
	if (fmt == 'g') {
		isg = 1;
		if (prec == 0)
			prec = 1;
		rounded(a, x - prec + 1);
		x = first(a);
		sci = x < -4 || x >= prec;
		prec = sci ? prec - 1 : prec - 1 - x;
	} else {
		sci = fmt == 'e';
		rounded(a, sci ? x - prec : -prec);
		x = first(a);
	}
	/* No zeros on the end with %g */
	if (isg && !alt)
		while (prec > 0 && !digit(a, (sci ? x : 0) - prec))
			prec--;

	i = sci ? x : x > 0 ? x : 0;
	last = (sci ? x : 0) - prec;
	for (; i >= last; i--) {
		*p++ = '0' + digit(a, i);
		if (i == (sci ? x : 0) && (prec || alt))
			*p++ = '.';
	}
	if (sci) {
		*p++ = big ? 'E' : 'e';
		*p++ = x < 0 ? '-' : '+';
		if (x < 0)
			x = -x;
		if (x > 99)
			*p++ = '0' + x / 100;
		*p++ = '0' + x / 10 % 10;
		*p++ = '0' + x % 10;
	}
	*p = 0;
}
