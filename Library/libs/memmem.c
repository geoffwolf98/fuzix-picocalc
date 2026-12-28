#include <string.h>

void *memmem(const void *hay, size_t len, const void *needle, size_t n)
{
	const char *p = hay;

	if (n == 0)
		return (void *)hay;
	for (; len >= n; len--, p++)
		if (*p == *(const char *)needle && !memcmp(p, needle, n))
			return (void *)p;
	return NULL;
}
