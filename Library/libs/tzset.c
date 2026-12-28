/*************************** TZSET ************************************/
#include <ctype.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

static char tzbuf0[6] = "GMT";
static char tzbuf1[6];

char *tzname[2] = { tzbuf0, tzbuf1  };

int daylight;
long timezone;

static long dstzone;
static long dstime[2];	/* Shift for winter/summer */
static uint16_t dsday[2];
static uint8_t dsdow[2];
static uint8_t dswom[2];
static uint8_t dsmon[2];
static uint8_t dsmode;

static uint8_t tzset_done;

static uint8_t dpair(char **p, unsigned long *v, uint16_t mul)
{
        register char *x = *p;
        long n;
        if (!isdigit(*x))
                return 2;	/* Error */
        if (isdigit(x[1])) {
                n = (*x - '0') * 10 + (x[1] - '0');
                x++;
        } else
                n = (*x - '0');
        x++;
        n *= mul;
        *v += n;
        if (*x == ':') {
                x++;
                *p = x;
                return 0;
        }
        /* No : - this is the last field */
        *p = x;
        return 1;
}

static char *parse_tzspec(char *in, long *l)
{
        uint_fast8_t negate  = 0, r;
        unsigned long v = 0;
        /* The offset element of a timezone is
                [+|-]hh[:mm][:ss] */
        if (*in == '-') {
                negate = 1;
                in++;
        } else if (*in == '+')
                in++;
        /* This pair is mandatory */
        r = dpair(&in, &v, 3600);
        if (r == 2)
                return NULL;
        if (r == 0)
                if (dpair(&in, &v, 60) == 0)
                        /* Back up over a final : */
                        if (dpair(&in, &v, 1) == 0)
                                in--;
        if (negate)
                *l = -v;
        else
                *l = v;
        return in;
}

/*
 *	POSIX has much to say about timezones and the implementations of it
 *	are not exactly small. Old Unix didn't do anything as fancy as this
 *
 *	We parse stuff the old way for now. For British Summer Time it's
 *	TZ=BST+01
 *
 *	We don't support the more advanced format which is
 *
 *	TZ=GMT00BST  (or BST01 - 1 hour is implied)
 *
 *	which gives a time zone and summer time variant with optional shift,
 *	but doesn't say when to apply it (which is 'magic' for the library)
 *
 *	POSIX then allows a very complex specification of exactly when time
 *	switches in terms of dates, days of week, last thursday and so on...
 *
 */

static char *tzunit(char *inp, char *tzstr, long *p, int required)
{
        register char *in = inp;
        char *pe = tzstr + 5;
        while(*in && isalpha(*in)) {
                if (tzstr < pe)
                        *tzstr++ = *in;
                in++;
        }
        *pe = 0;
        pe = parse_tzspec(in, p);
        /* It's ok not to have the numbers bit the second time and
           it implies one hour positive */
        if (pe == NULL) {
                if (required)
                        return NULL;
                else {
                        *p = timezone + 3600;
                        return in;
                }
        }
        return pe;
        
}

static char *parse_dst(char *p, int n)
{
	char *np;

        /* If we want to support the rest of the POSIX stuff we now need to
           parse the start/time and end/time fields. These are not simple
           Jn Julian date n (day 1-365, leap years ignored)
           n  Julian date n (day 0-365, leap years included)
           Mm.w.d day d of week w of month m week 5 always means 'last day d
              of the month'
           And of course we have to do something with the data!
         */
        if (*p == 'J') {
		p++;
		dsmode = 2;
		dsday[n] = strtoul(p, &p, 0);
	} else if (*p != 'M') {
		dsmode = 1;
		dsday[n] = strtoul(p, &p, 0);
	} else {
		/* M then m.w.d values */
		/* Keep dsmon 0 based to match tm */
		dsmon[n] = strtoul(p + 1, &p, 0) - 1 ;
                if (*p++ != '.')
                        return NULL;
                /* Week number */
                dswom[n] = strtoul(p, &p, 0);
                if (*p++ != '.')
                        return NULL;
                /* Day of week */
                dsdow[n] = strtoul(p, &p, 0);
                dsmode = 3;
	}
	if (*p != '/') {
		dstime[n] = 2 * 3600;	/* 02:00 is the default */
		return p;
	}
	np = parse_tzspec(p + 1, &dstime[n]);
	if (np == NULL) {
		dstime[n] = 0L;
		np = p + 1;
	}
	return np;
}	

void tzset(void)
{
        char *tz = getenv("TZ");
        register char *p;

        if (tzset_done)
                return;

        tzset_done = 1;
        memcpy(tzbuf0, "GMT", 4);
        timezone = 0 * 60 * 60L;        /* London */
        dsmode = 0;			/* No daylight savings */
        if (tz == NULL)
                return;
        p = tzunit(tz, tzbuf0, &timezone, 1);
        /* Not valid */
        if (p == NULL)
                return;
        if (isalpha(*p))
                p = tzunit(p, tzbuf1, &dstzone, 0);
        /* If no comma then we are not specifying when the zone changes,
           and presumably we should look it up somewhere */
        if (*p++ != ',')
                return;
	p = parse_dst(p, 0);
	if (p == NULL || *p++ != ',')
		return;
	parse_dst(p, 1);
}

/* Convert the week/day rule into a day of this month

   It's a bit odd as the meaning is:
           nth: 1		First day 'd' in the month
           nth: 2-4		Day 'd' in week 'nth' of month
           nth: 5		Last day 'd' in the month
 */

static int find_day(struct tm *tm, uint_fast8_t nth, uint_fast8_t d)
{
        extern const uint8_t __mon_lengths[2][12];
        /* What day of the week was the 1st ? */
        int first = (tm->tm_wday - (tm->tm_mday - 1) % 7 + 7) % 7;
        int day = 1 + (d - first + 7) % 7 + 7 * (nth - 1);

        if (day > __mon_lengths[__isleap(1900 + tm->tm_year)][tm->tm_mon])
                day -= 7;
        return day;
}

/* Is it past change n (0 is to summer time) of this year ? */
static uint_fast8_t past(struct tm *tm, int32_t secs, uint_fast8_t n)
{
	int now = tm->tm_yday, day = dsday[n];

	/* secs is winter time, but the end is given in summer time */
	if (n)
		secs += dstzone - timezone;
	if (dsmode == 3) {
		if (tm->tm_mon != dsmon[n])
			return tm->tm_mon > dsmon[n];
		now = tm->tm_mday;
		day = find_day(tm, dswom[n], dsdow[n]);
	}
	/* Days 1-365, don't count Feb 29th on leap year */
	if (dsmode == 2 && (now < 31 + 28 || !__isleap(tm->tm_year + 1900)))
		now++;
	return now > day || (now == day && secs >= dstime[n]);
}

/*
 *	tm is the time structure parsed assuming no local time. secs is
 *	the number of seconds of the day that have passed.
 *
 *	We return 0 if it's not summer time, 1 if it is
 */
static int8_t calc_is_dst(struct tm *tm, uint32_t secs)
{
	uint_fast8_t on, off;

	if (dsmode == 0)
		return 0;
	on = past(tm, secs, 0);
	off = past(tm, secs, 1);
	/* In the southern hemisphere the year starts in summer time */
	if (dsmode == 3 ? dsmon[0] > dsmon[1] : dsday[0] > dsday[1])
		return on || !off;
	return on && !off;
}

int32_t __is_dst(struct tm *tm, uint32_t secs)
{
        tm->tm_isdst = calc_is_dst(tm, secs);
        if (tm->tm_isdst == 1)
                return dstzone;
        else	/* Not, or unknown */
                return timezone;
}
