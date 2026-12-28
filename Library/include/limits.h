#ifndef __LIMITS_H
#define __LIMITS_H

#define CHAR_BIT	8		/* number of bits in a char */

#ifdef __INT_MAX__

/* The compiler knows */
#ifdef __CHAR_UNSIGNED__
#define CHAR_MIN	0
#define CHAR_MAX	255
#else
#define CHAR_MIN	(-128)
#define CHAR_MAX	127
#endif
#define SCHAR_MIN	(-128)
#define SCHAR_MAX	127
#define UCHAR_MAX	255
#define SHRT_MAX	__SHRT_MAX__
#define SHRT_MIN	(-SHRT_MAX - 1)
#define USHRT_MAX	(SHRT_MAX * 2U + 1)
#define INT_MAX 	__INT_MAX__
#define INT_MIN 	(-INT_MAX - 1)
#define UINT_MAX	(INT_MAX * 2U + 1)
#define LONG_MAX	__LONG_MAX__
#define LONG_MIN	(-LONG_MAX - 1L)
#define ULONG_MAX	(LONG_MAX * 2UL + 1)
#ifdef __LONG_LONG_MAX__
#define LLONG_MAX	__LONG_LONG_MAX__
#define LLONG_MIN	(-LLONG_MAX - 1LL)
#define ULLONG_MAX	(LLONG_MAX * 2ULL + 1)
#endif

#else

#define CHAR_MAX	127		/* maximum char value */
#define CHAR_MIN	(-127)		/* mimimum char value */
#define SCHAR_MAX	127		/* maximum signed char value */
#define SCHAR_MIN	(-127)		/* minimum signed char value */

#define SHRT_MAX	32767		/* maximum (signed) short value */
#define SHRT_MIN	(-32767)	/* minimum (signed) short value */
#define INT_MAX 	32767		/* maximum (signed) int value */
#define INT_MIN 	(-32767)	/* minimum (signed) int value */

#define LONG_MAX	2147483647	/* maximum (signed) long value */
#define LONG_MIN	(-2147483647)	/* minimum (signed) long value */

#define UCHAR_MAX	255		/* maximum unsigned char value */
#define USHRT_MAX	0xffff		/* maximum unsigned short value */
#define UINT_MAX	0xffff		/* maximum unsigned int value */
#define ULONG_MAX	0xffffffff	/* maximum unsigned long value */

#endif

#endif
