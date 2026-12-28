/* log(1 + x), also when x is too small to change 1. What gets lost in u is put right
   by x / (u - 1), as W. Kahan showed. */
#include <math.h>
#include "libm.h"

double log1p(double x)
{
	volatile double u = 1 + x;

	if (isnan(x) || u == 1)
		return x;
	if (u <= 0 || isinf(x))
		return log(u);
	return log(u) * (x / (u - 1));
}
