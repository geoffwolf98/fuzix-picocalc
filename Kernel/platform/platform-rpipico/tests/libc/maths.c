/* Prints what each function of math.h gives, as bits. maths.py runs it with the
   library of this computer and with ours, and compares. */
#ifdef HOST
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static void d(const char *n, double x, double y, double v)
{
	unsigned long w[2];
	unsigned int b[2];

	memcpy(b, &v, 8);
	printf("d %s %.9g %.9g %08x%08x\n", n, x, y, b[1], b[0]);
}
static void f(const char *n, float x, float y, float v)
{
	unsigned int b;

	memcpy(&b, &v, 4);
	printf("f %s %.9g %.9g %08x\n", n, (double)x, (double)y, b);
}
#define ONE(n) { #n, n, n##f }
static const struct { const char *n; double (*d)(double); float (*f)(float); } one[] = {
	ONE(sin), ONE(cos), ONE(tan), ONE(sinh), ONE(cosh), ONE(tanh), ONE(asin), ONE(acos), ONE(atan),
	ONE(asinh), ONE(acosh), ONE(atanh), ONE(exp), ONE(expm1), ONE(log), ONE(log10), ONE(log2), ONE(log1p),
	ONE(logb), ONE(sqrt), ONE(cbrt), ONE(fabs), ONE(floor), ONE(ceil), ONE(trunc), ONE(rint), ONE(round),
	ONE(nearbyint), ONE(erf), ONE(erfc), ONE(tgamma), ONE(lgamma), ONE(j0), ONE(j1), ONE(y0), ONE(y1) };
static const struct { const char *n; double (*d)(double, double); float (*f)(float, float); } two[] = {
	ONE(pow), ONE(atan2), ONE(fmod), ONE(hypot), ONE(copysign), ONE(fdim), ONE(fmax), ONE(fmin),
	ONE(nextafter), ONE(remainder) };
static const double in[] = { 0, 1e-9, 1e-3, .1, .5, .7853, 1, 1.5, 2, 2.5, 3.14159, 4.7, 7.3, 10, 21.7, 88, 100.25, 1e5, 1234567.8 };
#define N(a) (int)(sizeof(a) / sizeof(*a))

int main(void)
{
	static const char *const t[] = { "3.14", "1e3", "-2.5e-3", ".5", "12345678", "0.1" };
	int i, j, k, e;
	double x, y, ip;
	float fp;
	char *end;

	for (i = 0; i < N(one); i++)
		for (j = 0; j < 2 * N(in); j++) {
			x = j & 1 ? -in[j / 2] : in[j / 2];
			d(one[i].n, x, 0, one[i].d(x));
			f(one[i].n, x, 0, one[i].f(x));
		}
	for (i = 0; i < N(two); i++)
		for (j = 0; j < 2 * N(in); j += 3)
			for (k = 0; k < 2 * N(in); k += 5) {
				x = j & 1 ? -in[j / 2] : in[j / 2];
				y = k & 1 ? -in[k / 2] : in[k / 2];
				d(two[i].n, x, y, two[i].d(x, y));
				f(two[i].n, x, y, two[i].f(x, y));
			}
	for (j = 0; j < N(in); j++) {
		x = in[j];
		d("jn", x, 0, jn(3, x)), f("jn", x, 0, jnf(3, x));
		d("yn", x, 0, yn(3, x)), f("yn", x, 0, ynf(3, x));
		d("ldexp", x, 0, ldexp(x, 5)), f("ldexp", x, 0, ldexpf(x, 5));
		d("scalbn", x, 0, scalbn(x, -7)), f("scalbn", x, 0, scalbnf(x, -7));
		d("scalbln", x, 0, scalbln(x, 9)), f("scalbln", x, 0, scalblnf(x, 9));
		d("frexp", x, 0, frexp(x, &e) + e), f("frexp", x, 0, frexpf(x, &e) + e);
		d("modf", x, 0, modf(x, &ip)), d("modf2", x, 0, ip);
		f("modf", x, 0, modff(x, &fp)), f("modf2", x, 0, fp);
		d("lrint", x, 0, lrint(x)), f("lrint", x, 0, lrintf(x));
		d("lround", x, 0, lround(x)), f("lround", x, 0, lroundf(x));
		if (x)
			d("ilogb", x, 0, ilogb(x)), f("ilogb", x, 0, ilogbf(x));
	}
	d("isnan", 0, 0, isnan(nan("")) && isnan(nanf("")));
	for (j = 0; j < N(t); j++) {
		f("strtof", j, 0, strtof(t[j], &end));
		d("strtof end", j, 0, *end == 0);
	}
	puts("end");
	return 0;
}
