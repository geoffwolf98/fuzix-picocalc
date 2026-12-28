#include <stdlib.h>

extern double __strtod(const char *, char **, int);

float strtof(const char *nptr, char **endptr)
{
	return __strtod(nptr, endptr, 23);
}
