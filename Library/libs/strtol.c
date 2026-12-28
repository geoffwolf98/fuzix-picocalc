/*
 *	Text to a whole number. strtoll.c makes the long long ones of this.
 */

#include <ctype.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <limits.h>

#ifndef NUM
#define NUM	long
#define STRTOL	strtol
#define STRTOUL	strtoul
#endif

typedef unsigned NUM num_t;

static num_t do_conv(const char *nptr, char **endptr, int base, int is_signed)
{
	const char *p = nptr;
	const num_t top = (num_t)-1;
	num_t number = 0, limit;
	uint8_t negative = 0, overflow = 0, some = 0;

	if (endptr != NULL)
		*endptr = (char *)nptr;
	if (base == 1 || base > 36 || base < 0) {
		errno = EINVAL;
		return 0;
	}
	while (isspace((unsigned char)*p))
		p++;
	if (*p == '-' || *p == '+')
		negative = *p++ == '-';

	/* base = 0 means 0x is hex and 0nnn is octal, base = 16 means that a 0x is
	   allowed. Without a digit after it the 0 is all there is */
	if ((base == 0 || base == 16) && *p == '0' && (p[1] == 'x' || p[1] == 'X') &&
	    isxdigit((unsigned char)p[2])) {
		base = 16;
		p += 2;
	}
	if (base == 0)
		base = *p == '0' ? 8 : 10;

	for (;; p++) {
		uint8_t ch = *p;

		if (ch >= '0' && ch <= '9')
			ch -= '0';
		else if (isascii(ch) && isalpha(ch))
			ch = toupper(ch) - 'A' + 10;
		else
			break;
		if (ch >= base)
			break;
		some = 1;
		if (number > (top - ch) / base)
			overflow = 1;
		number = number * base + ch;
	}
	if (endptr != NULL && some)
		*endptr = (char *)p;

	if (is_signed) {
		limit = top / 2 + negative;
		if (overflow || number > limit) {
			errno = ERANGE;
			return limit;		/* the lowest one is its own negative */
		}
	} else if (overflow) {
		errno = ERANGE;
		return top;
	}
	return negative ? -number : number;
}

NUM STRTOL(const char *nptr, char **endptr, int base)
{
	return (NUM)do_conv(nptr, endptr, base, 1);
}

unsigned NUM STRTOUL(const char *nptr, char **endptr, int base)
{
	return do_conv(nptr, endptr, base, 0);
}
