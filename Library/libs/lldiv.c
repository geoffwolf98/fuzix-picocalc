#include <stdlib.h>

#ifdef __SIZEOF_LONG_LONG__
lldiv_t lldiv(long long a, long long b)
{
	lldiv_t r;

	r.quot = a / b;
	r.rem = a % b;
	return r;
}

long long llabs(long long a)
{
	return a < 0 ? -a : a;
}

long long atoll(const char *s)
{
	return strtoll(s, NULL, 10);
}
#endif
