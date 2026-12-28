/* printf.c
 *    Dale Schumacher                         399 Beacon Ave.
 *    (alias: Dalnefre')                      St. Paul, MN  55104
 *    dal@syntel.UUCP                         United States of America
 *
 * Altered to use stdarg, made the core function vfprintf.
 * Hooked into the stdio package using 'inside information'
 * Altered sizeof() assumptions, now assumes all integers except chars
 * will be either
 *  sizeof(xxx) == sizeof(long) or sizeof(xxx) == sizeof(short)
 *
 * -RDB
 */

#include "printf.h"

#ifdef BUILD_LIBM
extern void _fnum(double val, char fmt, int prec, int alt, char *ptmp);
#endif

/* The largest numbers there are */
#ifdef __SIZEOF_LONG_LONG__
typedef unsigned long long num_t;
#else
typedef unsigned long num_t;
#endif

/*
 * Output the given field: what comes before the number (its sign or 0x),
 * zeros, and the text itself, in at least width characters. Return the
 * number of characters output.
 */
static int prtfld(FILE * op, size_t maxlen, size_t ct, const char *buf, int len,
		  const char *pre, int zeros, int width, int ljustf,
		  int buffer_mode)
{
	register char ch;
	int cnt = len + zeros + strlen(pre);

	width = width > cnt ? width - cnt : 0;
	cnt += width;
	while (width || *pre || zeros || len) {
		if (width && (!ljustf || !(*pre || zeros || len))) {
			ch = ' ';
			--width;
		} else if (*pre)
			ch = *pre++;
		else if (zeros) {
			ch = '0';
			--zeros;
		} else {
			ch = *buf++;
			--len;
		}
		if (ct++ < maxlen)
			fputc(ch, op);
		if (ch == '\n' && buffer_mode == _IOLBF)
			fflush(op);
	}
	return cnt;
}

/* The digits of a number, written backwards from p. Nothing for 0 */
static char *digits(char *p, num_t v, unsigned int radix, char ten)
{
	unsigned long n, r;

#ifdef __SIZEOF_LONG_LONG__
	/* By hand: a real 64 bit division is a lot of code in every program */
	while (v >> 32) {
		unsigned long hi, mid;
		hi = v >> 32;
		r = hi % radix << 16 | (v >> 16 & 0xFFFF);
		mid = r / radix;
		r = r % radix << 16 | (v & 0xFFFF);
		v = ((num_t)(hi / radix) << 32) + ((num_t)mid << 16) + r / radix;
		r %= radix;
		*--p = r < 10 ? '0' + r : ten + r - 10;
	}
#endif
	for (n = v; n; n /= radix) {
		r = n % radix;
		*--p = r < 10 ? '0' + r : ten + r - 10;
	}
	return p;
}

int _vfnprintf(FILE * op, size_t maxlen, const char *fmt, va_list ap)
{
	register int i, ljustf, size, preci, dpoint, width, radix, cnt = 0;
	int len, zeros;
	char zero, sign, hash, ten;
	register char *ptmp;
	char *pre;
	num_t val;
	char prefix[4];
#ifdef BUILD_LIBM
	char tmp[400];		/* the most that _fnum() can make */
#else
	char tmp[66];		/* the bits of the largest number */
#endif
	int buffer_mode;

	/* This speeds things up a bit for unbuffered */
	buffer_mode = (op->mode & __MODE_BUF);
	op->mode &= (~__MODE_BUF);
	while (*fmt) {
		if (*fmt == '%') {
			if (buffer_mode == _IONBF)
				fflush(op);
			ljustf = 0;	/* left justify flag */
			sign = '\0';	/* sign char & status */
			zero = 0;	/* fill with zeros */
			width = 0;	/* min field width */
			dpoint = 0;	/* found decimal point */
			preci = -1;	/* max data width */
			radix = 10;	/* number base */
			ten = 'a';
			hash = 0;
			size = 0;	/* -2 char, -1 short, 1 long, 2 long long */
			pre = prefix;
			prefix[0] = 0;
			zeros = 0;
		      fmtnxt:for (i = 0, ++fmt;;
			     ++fmt) {
				if (*fmt < '0' || *fmt > '9')
					break;
				if (!i && !dpoint && *fmt == '0') {
					zero = 1;
					continue;
				}
				i *= 10;
				i += (*fmt - '0');
				if (dpoint)
					preci = i;
				else
					width = i;
			}
			switch (*fmt) {
			case '\0':	/* early EOS */
				--fmt;
				goto charout;

			case '-':	/* left justification */
				ljustf = 1;
				goto fmtnxt;

			case ' ':
				if (sign)
					goto fmtnxt;
				/* fall through */
			case '+':	/* leading sign flag */
				sign = *fmt;
				goto fmtnxt;

			case '#':
				hash = 1;
				goto fmtnxt;

			case '*':	/* parameter width value */
				i = va_arg(ap, int);
				if (dpoint)
					preci = i < 0 ? -1 : i;
				else if ((width = i) < 0) {
					ljustf = 1;
					width = -i;
				}
				goto fmtnxt;

			case '.':	/* secondary width field */
				dpoint = 1;
				preci = 0;
				goto fmtnxt;

			case 'l':	/* long data */
				++size;
				goto fmtnxt;

			case 'h':	/* short data */
				--size;
				goto fmtnxt;

			case 'j':	/* intmax_t */
			case 'L':
				size = 2;
				goto fmtnxt;

			case 'z':	/* size_t, ptrdiff_t */
			case 't':
				size = sizeof(size_t) > sizeof(int);
				goto fmtnxt;

			case 'n':	/* how much there is so far */
				ptmp = va_arg(ap, char *);
#ifdef __SIZEOF_LONG_LONG__
				if (size > 1)
					*(long long *)ptmp = cnt;
				else
#endif
				if (size > 0)
					*(long *)ptmp = cnt;
				else if (size == 0)
					*(int *)ptmp = cnt;
				else if (size == -1)
					*(short *)ptmp = cnt;
				else
					*ptmp = cnt;
				break;

			case 'b':	/* Unsigned binary */
				radix = 2;
				goto usproc;

			case 'o':	/* Unsigned octal */
				radix = 8;
				goto usproc;

			case 'p':	/* Pointer */
				size = sizeof(char *) > sizeof(int);
				zero = 1;
				width = 5;
				/* fall thru */

			case 'X':	/* Unsigned hexadecimal 'ABC' */
				ten = 'A';
				/* fall thru */

			case 'x':	/* Unsigned hexadecimal 'abc' */
				radix = 16;
				/* fall thru */

			case 'u':	/* Unsigned decimal */
			usproc:
				sign = 0;
				/* fall thru */

			case 'd':	/* Signed decimal */
			case 'i':
				i = *fmt == 'd' || *fmt == 'i';
#ifdef __SIZEOF_LONG_LONG__
				if (size > 1)
					val = va_arg(ap, unsigned long long);
				else
#endif
				if (size > 0) {
					val = va_arg(ap, unsigned long);
					if (i)
						val = (long)val;
				} else {
					val = va_arg(ap, unsigned int);
					if (size == 0)
						val = i ? (num_t)(int)val : val;
					else if (size == -1)
						val = i ? (num_t)(short)val : (unsigned short)val;
					else
						val = i ? (num_t)(signed char)val : (unsigned char)val;
				}
				if (i && val >> (sizeof(val) * 8 - 1)) {
					sign = '-';
					val = -val;
				}
				if (sign) {
					prefix[0] = sign;
					prefix[1] = 0;
				}
				ptmp = digits(tmp + sizeof(tmp), val, radix, ten);
				len = tmp + sizeof(tmp) - ptmp;
				if (hash && val && (radix == 16 || radix == 2)) {
					prefix[0] = '0';
					prefix[1] = radix == 2 ? 'b' : ten + 'x' - 'a';
					prefix[2] = 0;
				}
				/* The precision is the fewest digits */
				if (preci >= 0)
					zero = 0;
				else
					preci = 1;
				if (preci > len)
					zeros = preci - len;
				if (hash && radix == 8 && !zeros && (val || !len))
					zeros = 1;
				goto number;

			case 'c':	/* Character */
				tmp[0] = va_arg(ap, int);
				ptmp = tmp;
				len = 1;
				goto printit;

			case 's':	/* String */
				ptmp = va_arg(ap, char *);
				if (ptmp == NULL)
					ptmp = "(null)";
				/* With a precision there may be no 0 at its end */
				for (len = 0; len != preci && ptmp[len]; len++);
				goto printit;

#ifdef BUILD_LIBM
			case 'a':	/* float */
			case 'A':
			case 'e':
			case 'f':
			case 'g':
			case 'E':
			case 'F':
			case 'G':
				ptmp = tmp;
				_fnum(va_arg(ap, double),
				      *fmt, preci, hash, ptmp);
				if (*ptmp == '-')
					sign = *ptmp++;
				if (sign) {
					prefix[0] = sign;
					prefix[1] = 0;
				}
				/* Zeros go behind the 0x */
				if (*ptmp == '0' && (ptmp[1] | 32) == 'x') {
					i = strlen(prefix);
					prefix[i++] = *ptmp++;
					prefix[i++] = *ptmp++;
					prefix[i] = 0;
				}
				len = strlen(ptmp);
				/* Not in front of inf and nan */
				if (*ptmp < '0' || *ptmp > '9')
					zero = 0;
				/* fall thru */
#endif
			number:
				if (zero && !ljustf) {
					i = width - len - strlen(prefix);
					if (i > zeros)
						zeros = i;
				}
			printit:
				cnt += prtfld(op, maxlen, cnt, ptmp, len, pre, zeros,
					      width, ljustf, buffer_mode);
				break;

			default:	/* unknown character */
				goto charout;
			}
		} else {
		      charout:
			/* normal char out */
		        if (cnt < maxlen)
		                fputc(*fmt, op);
			++cnt;
			if (*fmt == '\n' && buffer_mode == _IOLBF)
				fflush(op);
		}
		++fmt;
	}
	op->mode |= buffer_mode;
	if (buffer_mode == _IONBF)
		fflush(op);
	if (buffer_mode == _IOLBF)
		op->bufwrite = op->bufstart;
	return (cnt);
}

int vfprintf(FILE * op, const char *fmt, va_list ap)
{
        return _vfnprintf(op, ~0, fmt, ap);
}
