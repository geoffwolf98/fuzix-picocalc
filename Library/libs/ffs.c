#include <strings.h>

/* The lowest bit that is set, from 1 on */
int ffs(int n)
{
	unsigned int u = n;
	int i = 1;

	if (u == 0)
		return 0;
	while (!(u & 1)) {
		u >>= 1;
		i++;
	}
	return i;
}
