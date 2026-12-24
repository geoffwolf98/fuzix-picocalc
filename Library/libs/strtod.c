/*
 *	Text to double. The nearest value for up to 15 digits with a small
 *	exponent, and within a few units of the last bit for the rest.
 */
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>

double strtod(const char *nptr, char **endptr)
{
	const char *p = nptr, *q;
	uint64_t m = 0;
	int e = 0, digits = 0, point = 0, neg = 0, eneg = 0, n = 0;
	double v, f;

	while (isspace((unsigned char)*p))
		p++;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	for (;; p++) {
		if (*p == '.' && !point) {
			point = 1;
			continue;
		}
		if (*p < '0' || *p > '9')
			break;
		digits = 1;
		/* 19 digits always fit, more make no difference */
		if (m < 1000000000000000000ULL) {
			m = m * 10 + (*p - '0');
			e -= point;
		} else
			e += !point;
	}
	if (!digits) {
		if (endptr)
			*endptr = (char *)nptr;
		return 0;
	}
	if (*p == 'e' || *p == 'E') {
		q = p + 1;
		if (*q == '-' || *q == '+')
			eneg = *q++ == '-';
		if (*q >= '0' && *q <= '9') {
			for (; *q >= '0' && *q <= '9'; q++)
				if (n < 10000)
					n = n * 10 + (*q - '0');
			e += eneg ? -n : n;
			p = q;
		}
	}
	if (endptr)
		*endptr = (char *)p;
	v = m;
	if (m) {
		eneg = e < 0;
		n = eneg ? -e : e;
		if (n > 700)
			n = 700;
		/* In steps that are exact, so that small ones round once */
		while (n) {
			int i = n > 22 ? 22 : n;
			n -= i;
			for (f = 1; i; i--)
				f *= 10;
			v = eneg ? v / f : v * f;
		}
	}
	return neg ? -v : v;
}
