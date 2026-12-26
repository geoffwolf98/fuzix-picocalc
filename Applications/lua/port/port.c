/* What Lua needs and the FUZIX library does not have */
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "port.h"
#undef snprintf
#undef sprintf
#undef strtod

/* FUZIX gives a program 4 kB of stack, above everything else. This is the last of
   what is below it, so the stack can grow into it. build.sh looks if it is. */
char lua_more_stack[20480] __attribute__((common, aligned(8)));

double lua_strtod(const char *s, char **end)
{
	const char *p = s;
	int neg = 0, e = 0, any = 0, dot = 0, x, eneg;
	double d = 0;

	while (isspace((unsigned char)*p))
		p++;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	if (p[0] != '0' || (p[1] | 32) != 'x')
		return strtod(s, end);
	for (p += 2; isxdigit((unsigned char)*p) || (*p == '.' && !dot); p++) {
		if (*p == '.') {
			dot = 1;
			continue;
		}
		any = 1;
		x = isdigit((unsigned char)*p) ? *p - '0' : (*p | 32) - 'a' + 10;
		if (d < 9007199254740992.0 * 16)
			d = d * 16 + x, e -= dot * 4;
		else
			e += dot ? 0 : 4;
	}
	if (!any) {
		if (end)
			*end = (char *)s;
		return 0;
	}
	if ((*p | 32) == 'p' && (isdigit((unsigned char)p[1]) || ((p[1] == '-' || p[1] == '+') && isdigit((unsigned char)p[2])))) {
		p++;
		eneg = *p == '-';
		if (!isdigit((unsigned char)*p))
			p++;
		for (x = 0; isdigit((unsigned char)*p); p++)
			if (x < 10000)
				x = x * 10 + *p - '0';
		e += eneg ? -x : x;
	}
	if (end)
		*end = (char *)p;
	d = ldexp(d, e);
	return neg ? -d : d;
}

/* Days since 1970 of a date in the Gregorian calendar */
static long days(long y, int m, int d)
{
	long era, doy;

	y -= m <= 2;
	era = (y >= 0 ? y : y - 399) / 400;
	y -= era * 400;
	doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return era * 146097 + y * 365 + y / 4 - y / 100 + doy - 719468;
}

/* Local time is what localtime() makes of it: look how far that is off */
time_t lua_mktime(struct tm *t)
{
	long y = t->tm_year + 1900L + t->tm_mon / 12;
	int m = t->tm_mon % 12;
	time_t want, at;
	struct tm *l;
	int i;

	if (m < 0)
		m += 12, y--;
	at = want = (time_t)days(y, m + 1, 1) * 86400 + (t->tm_mday - 1L) * 86400 + t->tm_hour * 3600L + t->tm_min * 60L + t->tm_sec;
	for (i = 0; i < 2; i++) {
		l = localtime(&at);
		if (!l)
			return -1;
		at += want - ((time_t)days(l->tm_year + 1900L, l->tm_mon + 1, l->tm_mday) * 86400 + l->tm_hour * 3600L + l->tm_min * 60L + l->tm_sec);
	}
	l = localtime(&at);
	if (l)
		*t = *l;
	return at;
}

static const char day_name[] = "Sunday\0   Monday\0   Tuesday\0  Wednesday\0Thursday\0 Friday\0   Saturday";
static const char month_name[] = "January\0  February\0 March\0    April\0    May\0      June\0     July\0     August\0   September\0October\0  November\0 December";

static int iso_week(const struct tm *t, long *year)
{
	int wd = (t->tm_wday + 6) % 7, w = (t->tm_yday - wd + 10) / 7;
	long y = t->tm_year + 1900L;
	int jan1;

	if (w < 1) {
		y--;
		w = 52;
		jan1 = (int)((days(y, 1, 1) + 4) % 7 + 7) % 7;		/* 0 is Sunday */
		if (jan1 == 4 || (jan1 == 3 && (y % 4 == 0 && (y % 100 || y % 400 == 0))))
			w = 53;
	} else if (w == 53) {
		jan1 = (int)((days(y + 1, 1, 1) + 4) % 7 + 7) % 7;
		if (jan1 >= 1 && jan1 <= 4)
			w = 1, y++;
	}
	*year = y;
	return w;
}

size_t lua_strftime(char *to, size_t size, const char *f, const struct tm *t)
{
	char b[40];
	const char *s;
	size_t n = 0, len;
	long y = t->tm_year + 1900L, wy;
	int h = t->tm_hour % 12 ? t->tm_hour % 12 : 12, w;

#define SUB(x) (b[lua_strftime(b, sizeof(b), x, t)] = 0)
#define NUM(x, v) snprintf(b, sizeof(b), x, v)
	for (; *f; f++) {
		s = b;
		b[0] = *f;
		b[1] = 0;
		if (*f == '%') {
			f++;
			if (*f == 'E' || *f == 'O')
				f++;
			w = iso_week(t, &wy);
			switch (*f) {
			case 'a': snprintf(b, sizeof(b), "%.3s", day_name + 10 * t->tm_wday); break;
			case 'A': s = day_name + 10 * t->tm_wday; break;
			case 'b': case 'h': snprintf(b, sizeof(b), "%.3s", month_name + 10 * t->tm_mon); break;
			case 'B': s = month_name + 10 * t->tm_mon; break;
			case 'c': SUB("%a %b %e %H:%M:%S %Y"); break;
			case 'C': NUM("%02ld", y / 100); break;
			case 'd': NUM("%02d", t->tm_mday); break;
			case 'D': case 'x': SUB("%m/%d/%y"); break;
			case 'e': NUM("%2d", t->tm_mday); break;
			case 'F': SUB("%Y-%m-%d"); break;
			case 'g': NUM("%02ld", wy % 100); break;
			case 'G': NUM("%ld", wy); break;
			case 'H': NUM("%02d", t->tm_hour); break;
			case 'I': NUM("%02d", h); break;
			case 'j': NUM("%03d", t->tm_yday + 1); break;
			case 'm': NUM("%02d", t->tm_mon + 1); break;
			case 'M': NUM("%02d", t->tm_min); break;
			case 'n': s = "\n"; break;
			case 'p': s = t->tm_hour < 12 ? "AM" : "PM"; break;
			case 'r': SUB("%I:%M:%S %p"); break;
			case 'R': SUB("%H:%M"); break;
			case 's': { struct tm c = *t; NUM("%ld", (long)lua_mktime(&c)); break; }
			case 'S': NUM("%02d", t->tm_sec); break;
			case 't': s = "\t"; break;
			case 'T': case 'X': SUB("%H:%M:%S"); break;
			case 'u': NUM("%d", t->tm_wday ? t->tm_wday : 7); break;
			case 'U': NUM("%02d", (t->tm_yday + 7 - t->tm_wday) / 7); break;
			case 'V': NUM("%02d", w); break;
			case 'w': NUM("%d", t->tm_wday); break;
			case 'W': NUM("%02d", (t->tm_yday + 7 - (t->tm_wday + 6) % 7) / 7); break;
			case 'y': NUM("%02ld", y % 100); break;
			case 'Y': NUM("%ld", y); break;
			case 'z': s = "+0000"; break;
			case 'Z': s = "UTC"; break;
			case 0: f--; break;
			}
		}
		len = strlen(s);
		if (n + len >= size)
			return 0;
		memcpy(to + n, s, len);
		n += len;
	}
	to[n] = 0;
	return n;
}
