#include <time.h>
#include "shared/timeutils/timeutils.h"

static void mp_time_localtime_get(timeutils_struct_time_t *t)
{
	time_t now = time(NULL);
	struct tm *l = localtime(&now);

	timeutils_seconds_since_1970_to_struct_time(now, t);
	if (l) {
		t->tm_year = l->tm_year + 1900;
		t->tm_mon = l->tm_mon + 1;
		t->tm_mday = l->tm_mday;
		t->tm_hour = l->tm_hour;
		t->tm_min = l->tm_min;
		t->tm_sec = l->tm_sec;
		t->tm_wday = (l->tm_wday + 6) % 7;
		t->tm_yday = l->tm_yday + 1;
	}
}

static mp_obj_t mp_time_time_get(void)
{
	return mp_obj_new_float((mp_float_t)mp_hal_time_ns() / 1e9);
}
