#include <math.h>
#include "libm.h"

float tanf(float x)
{
	double y;
	int n;

	if (!isfinite(x))
		return x - x;
	if (fabsf(x) < 0x1p-12f)
		return x;
	n = __rem_pio2f(x, &y);
	return __tandf(y, n & 1 ? -1 : 1);
}
