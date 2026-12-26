#include "libm.h"

double tan(double x)
{
	double y[2];
	int n;

	if (fabs(x) < 0.785398163397448)
		return __tan(x, 0.0, 1);
	if (!isfinite(x))
		return x - x;
	n = __rem_pio2(x, y);
	return __tan(y[0], y[1], n & 1 ? -1 : 1);
}
