#include <stdlib.h>

div_t div(int a, int b)
{
	div_t r;

	r.quot = a / b;
	r.rem = a % b;
	return r;
}

ldiv_t ldiv(long a, long b)
{
	ldiv_t r;

	r.quot = a / b;
	r.rem = a % b;
	return r;
}
