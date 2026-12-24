#include <time.h>
#include <unistd.h>
#include <errno.h>

/* Divide *tp by 10 and also return the remainder. This does not need a
   divide instruction */
static unsigned int div10quickm(unsigned long *tp)
{
	unsigned long q, r;
	q = (*tp >> 1) + (*tp >> 2);
	q = q + (q >> 4);
	q = q + (q >> 8);
	q = q + (q >> 16);
	q >>= 3;
	r = *tp - (((q << 2) + q) << 1);
	/* The estimate can be one too small */
	if (r > 9) {
		q++;
		r -= 10;
	}
	*tp = q;
	return r;
}

int clock_gettime(clockid_t clk_id, struct timespec *res)
{
  int r;
  unsigned long d;
  __ktime_t tmp;

  res->tv_nsec = 0;
  switch(clk_id) {
  case CLOCK_REALTIME:
    _time(&tmp, 0);
    res->tv_sec = tmp.low;
#ifndef NO_64BIT
    res->tv_sec |= ((uint64_t)tmp.high) << 32;
#endif
    return 0;
  case CLOCK_MONOTONIC:
    _time(&tmp, 1);
    res->tv_sec = tmp.low;
    d = res->tv_sec;
    /* We know that this wraps at 2^32 ticks which also means we know
       it'll fit 32bits */
    r = div10quickm(&d);
    res->tv_nsec = 100000000UL * r;
    res->tv_sec = d;
    return 0;
  default:
    errno = EINVAL;
  }
  return -1;
}