/* From MUSL */

#include <math.h>

// FIXME: use lanczos approximation

double tgamma(double x)
{
	int sign;
	double y;

	if (x < 0 && x == floor(x))
		return nan("");
	y = exp(lgamma_r(x, &sign));
	if (sign < 0)
		y = -y;
	return y;
}
