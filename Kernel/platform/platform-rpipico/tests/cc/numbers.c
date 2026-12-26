/* Numbers at their ends, in each size */
#include <stdio.h>
#include <math.h>
#include <stdint.h>
static void show(const char *s, long long v) { printf("%s %08lx%08lx\n", s, (unsigned long)(v >> 32), (unsigned long)v); }
int main(void)
{
	volatile int a = -2147483647 - 1, b = 7; volatile unsigned u = 4000000000u; volatile long long l = -1234567890123LL;
	volatile unsigned long long ul = 0xFEDCBA9876543210ull; volatile signed char c = -128; volatile unsigned short s = 65535;
	volatile double d = 1e10; volatile float f = 0.1f; int i;
	show("l/b", l / b); show("l%b", l % b); show("ul/u", ul / u); show("ul>>b", ul >> b); show("l>>b", l >> b); show("ul*l", ul * l);
	show("u+a", u + a); show("c*s", c * s); show("u/b", u / b); show("a/b", a / b); show("a%b", a % b); show("d", (long long)d); show("-l", -l);
	show("~ul", ~ul); show("l<ul", l < ul); show("l<b", l < b); show("a<u", a < u); show("c<s", c < s); show("s<<16", s << 16);
	printf("%g %g %g %g %d %d\n", d * f, d / 3, f + 0.2, sqrt(d), (int)(f * 100), f == 0.1);
	printf("%g %g %g\n", (double)ul, (double)l, (float)u);
	for (i = 1; i < 33; i += 5) printf("%x %x %d;", u >> i, u << i, a >> (i & 31)); puts("");
	c++; s++; f *= 3; d -= f; ul++; l--; printf("%d %d %.3f %.3f ", c, s, f, d); show("ul", ul); show("l", l);
	switch (l) { case -1234567890124LL: puts("yes"); break; default: puts("no"); }
	printf("%d %d\n", (int)sizeof(intptr_t), (uint8_t)300); return 0;
}
