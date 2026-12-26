/* What BBC BASIC needs and the FUZIX library does not have. long double is double here. */
#include <ctype.h>
#include <math.h>

long long llabs(long long n) { return n < 0 ? -n : n; }
long double floorl(long double x) { return floor(x); }
long double truncl(long double x) { return trunc(x); }

unsigned long long strtoull(const char *s, char **end, int base)
{
	const char *p = s, *first;
	unsigned long long v = 0;
	int neg = 0, d;

	while (isspace((unsigned char)*p))
		p++;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	if ((base == 0 || base == 16) && p[0] == '0' && (p[1] | 32) == 'x' && isxdigit((unsigned char)p[2]))
		p += 2, base = 16;
	else if (base == 0)
		base = *p == '0' ? 8 : 10;
	for (first = p;; p++) {
		if (isdigit((unsigned char)*p))
			d = *p - '0';
		else if (isalpha((unsigned char)*p))
			d = (*p | 32) - 'a' + 10;
		else
			break;
		if (d >= base)
			break;
		v = v * base + d;
	}
	if (end)
		*end = (char *)(p == first ? s : p);
	return neg ? -v : v;
}
