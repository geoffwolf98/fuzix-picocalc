/* Numbers as text of 6 bits for each character, the lowest first */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const char digits[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

long a64l(const char *s)
{
	uint32_t n = 0;
	int shift;
	const char *p;

	for (shift = 0; shift < 36 && *s && (p = strchr(digits, *s)) != NULL; shift += 6, s++)
		n |= (uint32_t)(p - digits) << shift;
	return (int32_t)n;
}

char *l64a(long v)
{
	static char b[7];
	uint32_t n = v;
	char *p = b;

	for (; n; n >>= 6)
		*p++ = digits[n & 63];
	*p = 0;
	return b;
}
