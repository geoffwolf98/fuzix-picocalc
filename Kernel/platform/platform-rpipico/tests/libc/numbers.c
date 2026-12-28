/* Text to numbers and back. On this computer (ON_PC) it prints the same lines */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <limits.h>

static uint64_t seed = 88172645463325252ULL;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed >> 16; }
static uint64_t sum, sum2;

static void one(const char *s, int show)
{
	union { double d; uint64_t u; } v; union { float f; uint32_t u; } w; char *e, *f; int r, q;

	errno = 0; v.d = strtod(s, &e); r = errno == ERANGE;
	errno = 0; w.f = strtof(s, &f); q = errno == ERANGE;
	if (v.d != v.d) v.u = 1; if (w.f != w.f) w.u = 1;
	sum = sum * 31 + v.u + (e - s) * 7; sum2 = sum2 * 31 + w.u + (f - s) * 7;
	if (show) printf("%.60s %08lx%08lx %d %d %08lx %d %d\n", s, (long)(uint32_t)(v.u >> 32), (long)(uint32_t)v.u, (int)(e - s), r, (long)w.u, (int)(f - s), q);
}

static void whole(const char *s, int base)
{
	char *e; long a; unsigned long b; long long c; unsigned long long d; int i, j, k, l;

#ifdef ON_PC	/* a long has 64 bits here */
	{ __int128 x; errno = 0; c = strtoll(s, &e, base); i = errno; if (i == ERANGE) a = c < 0 ? INT_MIN : INT_MAX; else if (c > INT_MAX) a = INT_MAX, i = ERANGE; else if (c < INT_MIN) a = INT_MIN, i = ERANGE; else a = c;
	  int neg = strchr(s, '-') != 0; errno = 0; d = strtoull(s, &e, base); j = errno; if (j != EINVAL) { uint64_t m = neg ? -d : d; if (j || m > UINT_MAX) b = UINT_MAX, j = ERANGE; else b = neg ? -m : m; } else b = 0; }
#else
	errno = 0; a = strtol(s, &e, base); i = errno; errno = 0; b = strtoul(s, &e, base); j = errno;
#endif
	errno = 0; c = strtoll(s, &e, base); k = errno; errno = 0; d = strtoull(s, &e, base); l = errno;
	printf("%s,%d: %d %u %lld %llu %d %d%d%d%d\n", s, base, (int)a, (unsigned)b, c, d, (int)(e - s), i != 0, j != 0, k != 0, l != 0);
}

int main(int argc, char *argv[])
{
	static const char *t[] = { "0", "-0", ".", "-.5e", "1e5x", "1e+", "+.e1", "inf", "-INFinity.", "infin", "nan", "nano", "0x", "0x1.8p3", "0X.8", "-0x1p-1074", "0x1p-1075", "0x1.8p-1075", "0x1.fffffffffffff8p1023",
		"0x1.fffffffffffff7ffffffffffffffffp0", "0x1.00000000000008p0", "0x1.00000000000008001p0", "0x1p1024", "0x1.ffffffp127", "0x1.fffffefp127", "0x1p-149", "0x1p-150", "0x.00000000000000000000001p90", "0x123456789abcdef123456789p-40", "0xg", "0x1p", "0x1p+",
		"1e308", "1.7976931348623157e308", "1.7976931348623158e308", "1.7976931348623159e308", "1e309", "4.9e-324", "2.4703282292062327e-324", "2.4703282292062328e-324", "2e-324", "1e-400", "2.2250738585072011e-308", "2.2250738585072014e-308",
		"9007199254740993", "9007199254740992.99999999999999999999999999999", "9007199254740993.00000000000000000000000000000000000000000000001", "0.1", "0.3", "1e23", "8.5e22", "123456789012345678901234567890", "3.4028235e38", "3.4028236e38", "3.40282356779733661637539395458e38",
		"1.4e-45", "7e-46", "7.1e-46", "16777217", "16777217.0000000000000000000001", "1e100000", "1e-100000", "0e99999", "  \t12", "00000000000000000000000000000000000000000000000000001", "0.00000000000000000000000000000000000000000000000000000000000001e60", "100000000000000000000000000000000000000000000e-44" };
	static const double v[] = { 0, 1, -1.5, 3.14159265358979, 1e10, 1e-5, 123456, 1234567, 0.1, 100, 1e300, 1e-300, 1023.999, 0.5, 2.5, 65535 };
	static const char *f[] = { "%a", "%A", "%.0a", "%.3a", "%+.1a", "%20a", "%020a", "%-20a", "%#a", "%#g", "%#.3g", "%#G", "%#.0f", "%#.0e", "%#x", "%g", "%.17g", "%e", "%F", "%.13a", "%.15A" };
	static const char *w[] = { "0", "-0", "7", "128", "-129", "08", "0x", "0xg", "0x1F", "-0x80000000", "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295", "4294967296", "-1", "+5", "-", "", " 42z", "zz", "9223372036854775807", "9223372036854775808", "-9223372036854775808",
		"-9223372036854775809", "18446744073709551615", "18446744073709551616", "99999999999999999999999", "-4294967295", "-4294967296" };
	char b[400]; int i, j, k, n;

	for (i = 0; i < (int)(sizeof(t) / sizeof(*t)); i++) one(t[i], 1);
	for (i = 0; i < 16; i++) for (j = 0; j < 21; j++) { if (f[j][2] == 'x') printf(f[j], (int)v[i % 9 == 4 ? 5 : i % 9]); else printf(f[j], v[i]); putchar(j == 20 ? '\n' : '|'); }
	printf("%f %F %E %a %5A %05f\n", 1e999, -1e999, 1e999, 1e999, 1e999, 1e999);
	for (i = 0; i < (int)(sizeof(w) / sizeof(*w)); i++) for (j = 0; j < 7; j++) whole(w[i], "\0\2\10\11\12\20\44"[j]);
	printf("%d %d %u %d %d %d %d\n", INT_MAX, INT_MIN, UINT_MAX, SHRT_MIN, SCHAR_MIN, UCHAR_MAX, (char)-1 == CHAR_MAX || CHAR_MIN == -128);
	for (i = 0; i < 6000; i++) {
		union { double d; uint64_t u; } x; union { float f; uint32_t u; } y;
		char *p = b;
		switch (i % 4) {
		case 0:		/* any digits */
			n = rnd() % 40 + 1; k = rnd() % n;
			for (j = 0; j < n; j++) { if (j == k) *p++ = '.'; *p++ = '0' + rnd() % 10; }
			sprintf(p, "e%d", (int)(rnd() % 700) - 360 + (rnd() % 2 ? 0 : 150)); break;
		case 1:		/* there and back */
			x.u = (uint64_t)rnd() << 32 | rnd(); if (x.d != x.d || x.d - x.d != 0) x.d = 1;
			sprintf(b, "%.17g", x.d); if (strtod(b, 0) != x.d) printf("not back: %s\n", b); break;
		case 2:		/* right in the middle between two floats, and next to it */
			y.u = rnd() & 0x7fffffff; if (y.u >= 0x7f000000) y.u = 0x3f800000; x.d = y.f; y.u++; x.d = (x.d + y.f) / 2;
			sprintf(b, "%.60e", x.d); if (i & 4) strcpy(strchr(b, 'e') - 1, "1e0"); break;
		case 3:		/* the middle between two whole doubles */
			x.d = 9007199254740992.0 + (rnd() & 0xffffff) * 2; sprintf(b, "%.0f", x.d); b[strlen(b) - 1]++; strcat(b, i & 4 ? ".0000000000000000000000000000000000000000000001" : ".000"); break;
		}
		one(b, i < 60);
	}
	printf("%08lx%08lx %08lx%08lx\n", (long)(uint32_t)(sum >> 32), (long)(uint32_t)sum, (long)(uint32_t)(sum2 >> 32), (long)(uint32_t)sum2);
	return 0;
}
