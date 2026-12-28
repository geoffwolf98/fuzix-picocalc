/* tanh(x) = (exp(2x) - 1) / (exp(2x) + 1), so that small ones stay exact */
#include <math.h>
#include "libm.h"

float tanhf(float x)
{
	float a = fabsf(x), t;

	if (isnan(x) || a < 0x1p-12f)
		return x;
	if (a >= 10)
		t = 1;
	else {
		t = expm1f(2 * a);
		t = a >= 1 ? 1 - 2 / (t + 2) : t / (t + 2);
	}
	return signbit(x) ? -t : t;
}
