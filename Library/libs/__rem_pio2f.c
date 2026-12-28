/* The rest of a float after taking away multiples of pi/2, as a double. The one for
   doubles is good for all of them, also the very large. */
#include <math.h>
#include "libm.h"

int __rem_pio2f(float x, double *y)
{
	double r[2];
	int n;

	if (fabsf(x) < 0x1.921fb4p-1f) {	/* pi/4: that one is not for these */
		*y = x;
		return 0;
	}
	n = __rem_pio2(x, r);
	*y = r[0] + r[1];
	return n;
}
