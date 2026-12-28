/* The real library on the emulated processor (see tests/arm/run.py), against known
   answers. Its input is 40000 bytes, byte i is i * 7 + i / 256. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int bad, n;
static void is(const char *what, long got, long want)
{
	n++;
	if (got != want)
		bad++, printf("%s: %ld, not %ld\n", what, got, want);
}

static unsigned char in[40000];

/* Decimal numbers in scanf: %f did nothing, and would have written a double */
static void scan_numbers(void)
{
	static const struct { const char *s; double v; int left; } t[] = {
		{ "3.14", 3.14, 0 }, { "1e3", 1e3, 0 }, { "-2.5E+2,", -250, ',' }, { "1.5e-3 7", 1.5e-3, '7' },
		{ ".5x", .5, 'x' }, { "7.", 7, 0 }, { "+12", 12, 0 }, { "123456789012.75", 123456789012.75, 0 },
		{ "0.1234567890123456789", 0.1234567890123456789, 0 }, { "  42", 42, 0 } };
	struct { float f; long next; } a;
	double d, e;
	char c;
	int i, k;

	for (i = 0; i < sizeof(t) / sizeof(*t); i++) {
		d = strtod(t[i].s, NULL);
		is("strtod", d == t[i].v, 1);
		a.f = 0, a.next = 12345, d = 0, c = 0;
		k = sscanf(t[i].s, "%f %c", &a.f, &c);
		is("%f count", k, 1 + (t[i].left != 0));
		is("%f", a.f == (float)t[i].v, 1);
		is("%f: what is next to it", a.next, 12345);
		is("%f: the rest", c, t[i].left);
		sscanf(t[i].s, "%lf", &d);
		is("%lf", d == t[i].v, 1);
	}
	is("two", sscanf("1.25 -3e2", "%lf%lf", &d, &e), 2);
	is("two, first", d == 1.25 && e == -300, 1);
	is("width", sscanf("123456", "%3lf%lf", &d, &e), 2);
	is("width, both", d == 123 && e == 456, 1);
	is("not kept", sscanf("1.5 2.5", "%*f%lf", &d), 1);
	is("not kept, second", d == 2.5, 1);
	is("no number", sscanf("abc", "%lf", &d), 0);
}

/* How printf writes whole numbers and text, and how scanf reads them */
#define P(want, ...) (snprintf(b, sizeof(b), __VA_ARGS__), strcmp(b, want) ? printf("printf: %s, not %s\n", b, want) : 0, is(want, strcmp(b, want), 0))
static void whole_numbers(void)
{
	char b[100], c[9];
	struct { char c, next; } h;
	struct { long long v; int next; } w;
	int i, k;
	unsigned int u;
	size_t z;
	FILE *f;
	static const char open[] = { 'a', 'b', 'c' };

	P("+12  |12   |00012|  012", "%+-5d|%-05d|%05d|%5.3d", 12, 12, 12, 12);
	P("|  |+| 0", "%.0d|%2.0u|%+.0d|%2d", 0, 0, 0, 0);
	P("0x3f 0X3F 017 0 0001", "%#x %#X %#o %#o %#04o", 63, 63, 15, 0, 1);
	P("-9223372036854775808 18446744073709551615 7", "%lld %llu %d", -9223372036854775807LL - 1, ~0ULL, 7);
	P("ffffffffffffffff 1000000000000 5", "%llx %lld %zu", ~0ULL, 1000000000000LL, (size_t)5);
	P("5 -1 -2147483648", "%hhd %hd %d", 261, 65535, -2147483647 - 1);
	P("abc|(null)|%", "%.3s|%s|%%", open, NULL);
	P("0", "%.*f", 0, 0.25);
	P("-003.14|  -3.1|+3", "%07.2f|%6.1f|%+.0f", -3.14159, -3.14159, 3.0);
	is("%c of 0", snprintf(b, sizeof(b), "a%cb", 0) == 3 && b[1] == 0 && b[2] == 'b', 1);
	k = snprintf(b, sizeof(b), "abc%nde", &i);
	is("%n", i == 3 && k == 5, 1);

	is("%x with 0x", sscanf("0x100 100", "%x %x", &u, &i) == 2 && u == 256 && i == 256, 1);
	is("%5i%2i", sscanf(" 0x12 0x34", "%5i%2i", &i, &k), 1);
	w.next = 77;
	is("%lld", sscanf("-1234567890123", "%lld", &w.v) == 1 && w.v == -1234567890123LL && w.next == 77, 1);
	h.next = 77;
	is("%hhd", sscanf("12", "%hhd", &h.c) == 1 && h.c == 12 && h.next == 77, 1);
	is("%zu", sscanf("70000", "%zu", &z) == 1 && z == 70000, 1);
	is("%8c, too few", sscanf("hello, world", "%8c%8c", b, c), 1);
	is("10e", sscanf("10e", "%f", (float *)b), 0);
	is("nothing", sscanf("  ", "%d", &i), EOF);

	i = strlcpy(b, "abcdef", 4);
	is("strlcpy", i == 6 && strcmp(b, "abc") == 0, 1);
	is("strlcpy, no room", strlcpy(NULL, "abc", 0), 3);
	is("strlcat", strlcat(b, "xyz", 5) == 6 && strcmp(b, "abcx") == 0, 1);

	/* reading, putting back, and where that is */
	f = fopen("known.tmp", "w+");
	if (f == NULL)
		return;
	fputs("hi", f);
	rewind(f);
	is("fgetc", fgetc(f), 'h');
	is("ungetc", ungetc('x', f), 'x');
	is("ftell", ftell(f), 0);
	is("fgetc x", fgetc(f), 'x');
	is("fgetc i", fgetc(f), 'i');
	is("end", fgetc(f), EOF);
	is("ungetc at the end", ungetc('z', f) == 'z' && fgetc(f) == 'z', 1);
	fclose(f);
	f = fopen("known.tmp", "a");
	is("ftell for a", ftell(f), 2);
	fclose(f);
	unlink("known.tmp");
}

int main(int argc, char **argv)
{
	static const char s[] = "ab\361cd\361e";
	char w[20], v[20], *p, *q;
	int i, a, b;
	short h;
	long l;
	volatile double x = 1.0 / 3;

	scan_numbers();
	whole_numbers();
	/* characters above 127, as a signed and as an unsigned number */
	is("strchr -15", strchr(s, -15) - s, 2);
	is("strchr 241", strchr(s, 241) - s, 2);
	is("strchr none", (long)strchr(s, -16), 0);
	is("strchr 0", strchr(s, 0) - s, 7);
	is("strrchr -15", strrchr(s, -15) - s, 5);
	is("strrchr 241", strrchr(s, 241) - s, 5);
	is("strrchr a", strrchr(s, 'a') - s, 0);
	is("strrchr 0", strrchr(s, 0) - s, 7);
	is("strrchr none", (long)strrchr(s, 'x'), 0);
	is("memchr -15", (char *)memchr(s, -15, 7) - s, 2);
	is("memchr 241", (char *)memchr(s, 241, 7) - s, 2);
	is("memchr short", (long)memchr(s, 241, 2), 0);

	is("scan %n", sscanf(" 120 PRINT", "%d%n", &a, &b), 1);
	is("scan %n number", a, 120);
	is("scan %n count", b, 4);
	b = 0;
	is("scan %n at the end", sscanf("7", "%d%n", &a, &b), 1);
	is("scan %n at the end, count", b, 1);
	b = 0;
	is("scan %n after spaces", sscanf("10 , 20", "%d ,%n%d", &a, &b, &i), 2);
	is("scan %n after spaces, count", b, 4);
	is("scan %n after spaces, second", i, 20);
	h = 0;
	is("scan %hn", sscanf("abc 5", "%s%hn", w, &h), 1);
	is("scan %hn count", h, 3);
	b = 99;
	is("scan no match", sscanf("FRED", "%d%n", &a, &b), 0);
	is("scan no match, %n left alone", b, 99);
	is("scan %*s", sscanf("one two 3", "%*s %s %d", w, &a), 2);
	is("scan %*s word", strcmp(w, "two"), 0);
	is("scan %*s number", a, 3);
	is("scan %*d", sscanf("1 2", "%*d %d", &a), 1);
	is("scan %*d number", a, 2);
	is("scan %[", sscanf("ab-12", "%[a-z]-%[0-9]", w, v), 2);
	is("scan %[ first", strcmp(w, "ab"), 0);
	is("scan %[ second", strcmp(v, "12"), 0);
	is("scan nothing", sscanf("", "%d", &a), EOF);
	is("scan literal", sscanf("5% 6", "%d%% %ld", &a, &l), 2);
	is("scan literal, second", l, 6);

	is("tan 1", tan(1.0) * 1e9, 1557407724L);
	is("tan 2", tan(2.0) * 1e8, -218503986L);
	is("trunc", trunc(-2.7) * 10, -20);

	{
		volatile double zero = 0, one = 1;
		double inf = one / zero, no = zero / zero, tiny = 1e-310;
		float finf = one / zero;

		is("isinf", !!isinf(inf) * 4 + !!isinf(-inf) * 2 + !!isinf(1e300), 6);
		is("isinf float", !!isinf(finf), 1);
		is("isnan", !!isnan(no) * 4 + !!isnan(inf) * 2 + !!isnan(one), 4);
		is("isfinite", !!isfinite(one) * 8 + !!isfinite(-1e308) * 4 + !!isfinite(inf) * 2 + !!isfinite(no), 12);
		is("signbit", !!signbit(-one) * 2 + !!signbit(one), 2);
		is("fpclassify inf", fpclassify(inf), FP_INFINITE);
		is("fpclassify nan", fpclassify(no), FP_NAN);
		is("fpclassify 1", fpclassify(one), FP_NORMAL);
		is("fpclassify 1e300", fpclassify(1e300), FP_NORMAL);
		is("fpclassify 0", fpclassify(zero), FP_ZERO);
		is("fpclassify tiny", fpclassify(tiny), FP_SUBNORMAL);
		is("fmax", fmax(no, 2.0) * 10, 20);
		is("round", round(2.5) * 10, 30);
		is("pow", pow(2.0, 0.5) * 1e9, 1414213562L);
		is("exp", exp(1.0) * 1e8, 271828182L);
		is("log", log(10.0) * 1e8, 230258509L);
		is("fmod", fmod(7.5, 2.0) * 10, 15);
		is("floor", floor(-1.5) * 10, -20);
		is("sqrt", sqrt(2.0) * 1e9, 1414213562L);
	}

	/* A partly used buffer and then a large piece */
	is("fread 5", fread(in, 1, 5, stdin), 5);
	is("fread all, from a pipe", fread(in + 5, 1, 39995, stdin), 39995);
	for (i = 0; i < 40000 && in[i] == (unsigned char)(i * 7 + i / 256); i++);
	is("fread right up to", i, 40000);

	/* Writing after reading to the end of a file, without fseek() */
	{
		FILE *f = fopen(argv[1], "w+");

		is("fread empty", fread(w, 1, 5, f), 0);
		is("fwrite after the end", fwrite("hello", 1, 5, f), 5);
		rewind(f);
		is("fgetc", fgetc(f), 'h');
		while ((i = fgetc(f)) != EOF)
			a = i;
		is("last", a, 'o');
		is("fputc after the end", fputc('!', f), '!');
		is("fseek", fseek(f, 0L, SEEK_SET), 0);
		is("fread all of it", fread(w, 1, 20, f), 6);
		is("what was written", memcmp(w, "hello!", 6), 0);
		is("fseek back", fseek(f, 2L, SEEK_SET), 0);
		is("write in the middle", fwrite("LL", 1, 2, f), 2);
		is("ftell", ftell(f), 4);
		rewind(f);
		memset(w, 0, 20);
		fread(w, 1, 20, f);
		is("after that", memcmp(w, "heLLo!", 6), 0);
		is("fclose", fclose(f), 0);

		/* Going back after a read larger than the buffer, and after the end */
		f = fopen(argv[1], "w+");
		fwrite(in, 1, 5000, f);
		rewind(f);
		fgetc(f);
		is("large read", fread(in + 20000, 1, 3000, f), 3000);
		is("fseek after it", fseek(f, 2900L, SEEK_SET), 0);
		is("reads the right place", fgetc(f), in[2900]);
		is("fseek on", fseek(f, 10L, SEEK_CUR), 0);
		is("reads there", fgetc(f), in[2911]);
		is("to the end", fread(in + 20000, 1, 5000, f), 5000 - 2912);
		is("feof", !!feof(f), 1);
		is("fseek from the end", fseek(f, -3L, SEEK_END), 0);
		is("reads 3 before it", fgetc(f), in[4997]);
		fread(in + 20000, 1, 100, f);
		is("fseek close to the end", fseek(f, 4998L, SEEK_SET), 0);
		is("not feof", !!feof(f), 0);
		is("reads 2 before it", fgetc(f), in[4998]);
		fclose(f);
	}

	/* A result that is no number was a large one */
	is("root of -8", isnan(pow(-8.0, x)), 1);
	is("NAN", isnan((double)NAN), 1);
	is("atan2 of it", isnan(atan2(NAN, x)), 1);

	/* What does not fit gives NULL, and the old block is still good */
	p = malloc(100);
	memset(p, 'x', 100);
	is("realloc too much", (long)realloc(p, 0x700000), 0);
	is("realloc keeps the old", p[0] == 'x' && p[99] == 'x', 1);
	malloc(8);
	q = realloc(p, 3000);
	is("realloc more", q && q[0] == 'x' && q[99] == 'x', 1);
	printf("%d checks, %d bad\n", n, bad);
	return bad != 0;
}
