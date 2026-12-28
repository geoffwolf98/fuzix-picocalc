/* A date and time as text, in English */
#include <time.h>
#include <string.h>

static const char days[] = "Sunday\0   Monday\0   Tuesday\0  Wednesday\0Thursday\0 Friday\0   Saturday\0";
static const char months[] = "January\0  February\0 March\0    April\0    May\0      June\0     "
	"July\0     August\0   September\0October\0  November\0 December\0";

struct out {
	char *p;
	size_t left;		/* with the 0 at the end */
};

static void put(struct out *o, const char *s, int n)
{
	while (n-- && *s) {
		if (o->left)
			o->left--, *o->p++ = *s;
		s++;
	}
}

static void num(struct out *o, long v, int width, char fill)
{
	char b[14], *p = b + sizeof(b) - 1;
	int neg = v < 0;

	*p = 0;
	if (neg)
		v = -v;
	do {
		*--p = '0' + v % 10;
		v /= 10;
		width--;
	} while (v || (width > 0 && fill == '0' && p > b + 1));
	while (width-- > 0 && p > b + 1)
		*--p = fill;
	if (neg)
		*--p = '-';
	put(o, p, sizeof(b));
}

/* The week of the year that has the Thursday of this one, and which year that is */
static int isoweek(const struct tm *t, long *year)
{
	int wday = (t->tm_wday + 6) % 7;		/* Monday is 0 */
	int thursday = t->tm_yday - wday + 3;

	*year = t->tm_year + 1900L;
	if (thursday < 0) {
		--*year;
		thursday += __isleap(*year) ? 366 : 365;
	} else if (thursday >= (__isleap(*year) ? 366 : 365)) {
		thursday -= __isleap(*year) ? 366 : 365;
		++*year;
	}
	return thursday / 7 + 1;
}

static void format(struct out *o, const char *f, const struct tm *t)
{
	const char *name;
	struct tm copy;
	long year = t->tm_year + 1900L, n;
	int h12 = t->tm_hour % 12 ? t->tm_hour % 12 : 12;

	for (; *f; f++) {
		if (*f != '%') {
			put(o, f, 1);
			continue;
		}
		f++;
		if (*f == 'E' || *f == 'O')
			f++;
		switch (*f) {
		case 0:
			return;
		case 'a': case 'A':
			name = t->tm_wday >= 0 && t->tm_wday < 7 ? days + 10 * t->tm_wday : "?";
			put(o, name, *f == 'a' ? 3 : 10);
			break;
		case 'b': case 'h': case 'B':
			name = t->tm_mon >= 0 && t->tm_mon < 12 ? months + 10 * t->tm_mon : "?";
			put(o, name, *f == 'B' ? 10 : 3);
			break;
		case 'c': format(o, "%a %b %e %H:%M:%S %Y", t); break;
		case 'C': num(o, year / 100, 2, '0'); break;
		case 'd': num(o, t->tm_mday, 2, '0'); break;
		case 'D': case 'x': format(o, "%m/%d/%y", t); break;
		case 'e': num(o, t->tm_mday, 2, ' '); break;
		case 'F': format(o, "%Y-%m-%d", t); break;
		case 'g': isoweek(t, &n); num(o, n % 100, 2, '0'); break;
		case 'G': isoweek(t, &n); num(o, n, 1, '0'); break;
		case 'H': num(o, t->tm_hour, 2, '0'); break;
		case 'I': num(o, h12, 2, '0'); break;
		case 'j': num(o, t->tm_yday + 1, 3, '0'); break;
		case 'm': num(o, t->tm_mon + 1, 2, '0'); break;
		case 'M': num(o, t->tm_min, 2, '0'); break;
		case 'n': put(o, "\n", 1); break;
		case 'p': put(o, t->tm_hour >= 12 ? "PM" : "AM", 2); break;
		case 'r': format(o, "%I:%M:%S %p", t); break;
		case 'R': format(o, "%H:%M", t); break;
		case 's': copy = *t; num(o, (long)mktime(&copy), 1, '0'); break;
		case 'S': num(o, t->tm_sec, 2, '0'); break;
		case 't': put(o, "\t", 1); break;
		case 'T': case 'X': format(o, "%H:%M:%S", t); break;
		case 'u': num(o, t->tm_wday ? t->tm_wday : 7, 1, '0'); break;
		case 'U': num(o, (t->tm_yday + 7 - t->tm_wday) / 7, 2, '0'); break;
		case 'V': num(o, isoweek(t, &n), 2, '0'); break;
		case 'w': num(o, t->tm_wday, 1, '0'); break;
		case 'W': num(o, (t->tm_yday + 7 - (t->tm_wday + 6) % 7) / 7, 2, '0'); break;
		case 'y': num(o, year % 100, 2, '0'); break;
		case 'Y': num(o, year, 1, '0'); break;
		case 'z':
			/* This library has the seconds to the east */
			tzset();
			copy = *t;
			n = (long)(timegm(&copy) - (copy = *t, mktime(&copy))) / 60;
			put(o, n < 0 ? "-" : "+", 1);
			if (n < 0)
				n = -n;
			num(o, n / 60 * 100 + n % 60, 4, '0');
			break;
		case 'Z':
			tzset();
			if (t->tm_isdst >= 0)
				put(o, tzname[t->tm_isdst > 0], 10);
			break;
		case '%': put(o, "%", 1); break;
		default:	/* no such thing: as it is */
			put(o, "%", 1);
			put(o, f, 1);
		}
	}
}

size_t strftime(char *s, size_t max, const char *f, const struct tm *t)
{
	struct out o;

	o.p = s;
	o.left = max;
	format(&o, f, t);
	/* It has to fit with the 0 */
	if (o.left == 0) {
		if (max)
			*s = 0;
		return 0;
	}
	*o.p = 0;
	return o.p - s;
}
