/* snprintf() with long long, infinity and %a, for one conversion at a time. Used by
   Lua and by BBC BASIC. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* 0x1.8p+1, as %a */
static char *hex_float(char *p, double d, int digits, int upper)
{
	const char *hex = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	union { double d; unsigned long long u; } v;
	unsigned long long m;
	int e, i;

	v.d = d;
	m = v.u & 0xFFFFFFFFFFFFFULL;
	e = (int)(v.u >> 52 & 0x7FF);
	if (v.u >> 63)
		*p++ = '-';
	*p++ = '0';
	*p++ = upper ? 'X' : 'x';
	if (digits >= 0 && digits < 13) {	/* to the nearest */
		m |= (unsigned long long)(e != 0) << 52;
		m += 1ULL << (51 - digits * 4);
		m &= ~((1ULL << (52 - digits * 4)) - 1);
		*p++ = '0' + (int)(m >> 52);
		m &= 0xFFFFFFFFFFFFFULL;
	} else
		*p++ = e ? '1' : '0';
	if (digits < 0)
		for (digits = 13; digits && !(m >> (52 - digits * 4) & 15); digits--);
	if (digits)
		*p++ = '.';
	for (i = 1; i <= digits; i++)
		*p++ = i > 13 ? '0' : hex[m >> (52 - i * 4) & 15];
	*p++ = upper ? 'P' : 'p';
	e = v.u << 1 ? (e ? e - 1023 : -1022) : 0;
	*p++ = e < 0 ? '-' : '+';
	if (e < 0)
		e = -e;
	for (i = 1000; i > 1 && e < i; i /= 10);
	for (; i; i /= 10)
		*p++ = '0' + e / i % 10;
	*p = 0;
	return p;
}

/* Lua asks for one conversion, perhaps with other text around it. Integers with ll,
   infinity, not a number and %a are done here, the rest by the library. */
int lua_snprintf(char *to, size_t size, const char *f, ...)
{
	const char *p = strchr(f, '%'), *q;
	char num[80], *n = num + sizeof(num), *body, sign = 0;
	int left = 0, zero = 0, alt = 0, width = 0, prec = -1, longs = 0, len, r, lead, room;
	unsigned long long v;
	double d;
	va_list a;

	va_start(a, f);
	q = p ? p + 1 : f;
	for (; p && *q && strchr("-+ #0", *q); q++) {
		if (*q == '-') left = 1;
		else if (*q == '0') zero = 1;
		else if (*q == '#') alt = 1;
		else if (*q == '+' || !sign) sign = *q;
	}
	while (p && isdigit((unsigned char)*q))
		width = width * 10 + *q++ - '0';
	if (p && *q == '.')
		for (prec = 0, q++; isdigit((unsigned char)*q); q++)
			prec = prec * 10 + *q - '0';
	while (p && *q == 'l')
		longs++, q++;
	if (longs == 2 && strchr("diuoxX", *q)) {
		int base = *q == 'o' ? 8 : *q == 'x' || *q == 'X' ? 16 : 10;
		const char *digit = *q == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";

		v = va_arg(a, unsigned long long);
		if (*q != 'd' && *q != 'i')
			sign = 0;
		else if ((long long)v < 0)
			v = -v, sign = '-';
		body = n;
		*--body = 0;
		if (alt && base == 16 && v)
			lead = 2;
		else
			lead = 0;
		for (; v; v /= base)
			*--body = digit[v % base];
		len = num + sizeof(num) - 1 - body;
		if (prec < 0 && !len)
			*--body = '0', len++;
		if (prec > 60)
			prec = 60;
		while (len < prec)
			*--body = '0', len++;
		if (alt && base == 8 && *body != '0')
			*--body = '0', len++;
		if (zero && !left && prec < 0)
			while (len < width - lead - !!sign && len < 60)
				*--body = '0', len++;
		if (lead)
			*--body = *q, *--body = '0';
		if (sign)
			*--body = sign;
	} else if (p && *q && strchr("aAeEfFgG", *q)) {
		d = va_arg(a, double);
		if (isnan(d) || isinf(d)) {
			int up = isupper((unsigned char)*q);
			body = num + 1;
			strcpy(body, isnan(d) ? up ? "NAN" : "nan" : up ? "INF" : "inf");
			if (signbit(d))
				sign = '-';
			if (sign)
				*--body = sign;
		} else if (*q == 'a' || *q == 'A') {
			body = num + 1;
			hex_float(body, d, prec, *q == 'A');
			if (sign && *body != '-')
				*--body = sign;
		} else {
			va_end(a);
			va_start(a, f);
			goto library;
		}
	} else {
library:
		r = vsnprintf(to, size, f, a);
		va_end(a);
		return r;
	}
	va_end(a);
	/* Text before, blanks, the number, blanks, text after */
	len = strlen(body);
	r = 0;
	room = size;
#define PUT(c) do { if (r < room - 1) to[r] = (c); r++; } while (0)
	for (; f < p; f++)
		PUT(*f);
	for (width -= len; !left && width > 0; width--)
		PUT(' ');
	while (*body)
		PUT(*body++);
	for (; width > 0; width--)
		PUT(' ');
	for (q++; *q; q++)
		PUT(*q);
	if (room)
		to[r < room ? r : room - 1] = 0;
	return r;
}
