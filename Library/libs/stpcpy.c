#include <string.h>

char *stpcpy(char *to, const char *from)
{
	while ((*to = *from++) != 0)
		to++;
	return to;
}

/* The rest is filled with 0. If it does not fit there is none at the end */
char *stpncpy(char *to, const char *from, size_t n)
{
	char *end;

	while (n && *from) {
		*to++ = *from++;
		n--;
	}
	end = to;
	while (n--)
		*to++ = 0;
	return end;
}
