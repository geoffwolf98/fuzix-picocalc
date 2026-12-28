/* The library's number code, against that of this computer */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
void _fnum(double, char, int, int, char *);
double fz_strtod(const char *, char **);
int __rem_pio2(double, double *);

int main(void)
{
	static const char *const text[] = { "0.25", "1e2", "12abc", "  -3.5e", "abc", ".", "5.", ".5", "1e400", "-0", "1e-5x" };
	char a[500], b[500], f[8], *e, *g;
	int i, bad = 0;
	double worst = 0;

	for (i = 0; i < 200000; i++) {
		union { double d; uint64_t u; } v;
		int k = rand() % 4, p = rand() % 20;
		char c = "efgEG"[rand() % 5];
		v.u = ((uint64_t)rand() << 33) ^ ((uint64_t)rand() << 11) ^ rand();
		if (k == 1) v.d = (rand() % 200000 - 100000) / 1000.0;
		if (k == 2) v.d = (rand() % 2001 - 1000) * 0.125;
		if (k == 3) v.d = rand() / (double)(1 + rand() % 1000);
		if (isnan(v.d) || isinf(v.d))
			continue;
		sprintf(f, "%%.*%c", c);
		sprintf(b, f, p, v.d);
		_fnum(v.d, c, p, 0, a);
		if (strcmp(a, b) && bad++ < 5)
			printf("%s %d: %s not %s\n", f, p, a, b);
		sprintf(b, "%.*g", 1 + rand() % 15, v.d);
		if (k && fz_strtod(b, 0) != strtod(b, 0) && bad++ < 5)
			printf("strtod %s\n", b);
		if (k) {
			double y[2];
			int n = __rem_pio2(v.d = k == 1 ? v.d * 1000 : v.d / 10000, y) & 3;
			long double t = (long double)y[0] + y[1], s;
			s = n == 0 ? sinl(t) : n == 1 ? cosl(t) : n == 2 ? -sinl(t) : -cosl(t);
			if (fabsl(v.d) < 1e6 && fabsl(s - sinl(v.d)) > worst)
				worst = fabsl(s - sinl(v.d));
		}
	}
	for (i = 0; i < sizeof(text) / sizeof(*text); i++) {
		double x = fz_strtod(text[i], &e), y = strtod(text[i], &g);
		if ((x != y || e != g) && ++bad)
			printf("strtod %s: %g not %g\n", text[i], x, y);
	}
	printf("%d wrong, largest error of an angle %g\n", bad, worst);
	return bad || worst > 1e-14;
}
