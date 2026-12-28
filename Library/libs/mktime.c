/* The time that a struct tm is, from its year, month, day, hour, minute and second. They
   may be out of their range: the 32nd of January is the 1st of February. Puts all of it
   in order as well. */
#include <time.h>

/* Days from 1 January 1970 to the first of March of the year y, as if all the years
   were that long since the year 0 */
static long days(long y, int mon, long day)
{
	long era;

	/* The year starts in March here, so that a leap day is the last one */
	mon -= 2;
	if (mon < 0) {
		mon += 12;
		y--;
	}
	era = (y >= 0 ? y : y - 399) / 400;
	y -= era * 400;
	return era * 146097L + y * 365 + y / 4 - y / 100 + (mon * 153 + 2) / 5 + day - 719469L;
}

time_t timegm(struct tm *tp)
{
	long y = tp->tm_year + 1900L + tp->tm_mon / 12;
	int mon = tp->tm_mon % 12;
	time_t t;

	if (mon < 0) {
		mon += 12;
		y--;
	}
	t = (time_t)days(y, mon, tp->tm_mday) * 86400 + (time_t)tp->tm_hour * 3600 +
		(time_t)tp->tm_min * 60 + tp->tm_sec;
	gmtime_r(&t, tp);
	return t;
}

time_t mktime(struct tm *tp)
{
	struct tm l = *tp, u;
	time_t want = timegm(&l), t = want, off;
	int i;

	/* How far the local time is from that one, which depends on the time of the year.
	   In the hour that the clock leaves out there is no answer: near enough then */
	for (i = 0; i < 3; i++) {
		localtime_r(&t, &l);
		u = l;
		off = want - timegm(&u);
		if (off == 0)
			break;
		t += off;
	}
	localtime_r(&t, tp);
	return t;
}
