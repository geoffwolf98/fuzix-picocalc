#include <math.h>

/* The logarithm of a large one has too few digits in a float */
float tgammaf(float x)
{
	return tgamma(x);
}
