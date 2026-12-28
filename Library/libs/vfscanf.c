/*
 * This file based on scanf.c from 'Dlibs' on the atari ST  (RdeBath)
 *
 * 19-OCT-88: Dale Schumacher
 * > John Stanley has again been a great help in debugging, particularly
 * > with the printf/scanf functions which are his creation.  
 *
 *    Dale Schumacher                         399 Beacon Ave.
 *    (alias: Dalnefre')                      St. Paul, MN  55104
 *    dal@syntel.UUCP                         United States of America
 *  "It's not reality that's important, but how you perceive things."
 *
 * The tables for decimal numbers are taken from ucLinux libc and are LGPL v2.
 * strtod() makes the number.
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include <stdarg.h>

/* #define	skip()	do{c=getc(fp); if (c<1) goto done;}while(isspace(c))*/

/* c is always one character ahead of what has been used */
#define next()	(used++, fgetc(fp))
#define	skip()	while(isspace(c)) { if ((c=next())<1) goto done; }

#ifdef BUILD_LIBM
/* fp scan actions */
#define F_NADA	0	/* just change state */
#define F_SIGN	1	/* set sign */
#define F_ESIGN	2	/* set exponent's sign */
#define F_INT	3	/* adjust integer part */
#define F_FRAC	4	/* adjust fraction part */
#define F_EXP	5	/* adjust exponent part */
#define F_QUIT	6

#define NSTATE	8
#define FS_INIT		0	/* initial state */
#define FS_SIGNED	1	/* saw sign */
#define FS_DIGS		2	/* saw digits, no . */
#define FS_DOT		3	/* saw ., no digits */
#define FS_DD		4	/* saw digits and . */
#define FS_E		5	/* saw 'e' */
#define FS_ESIGN	6	/* saw exp's sign */
#define FS_EDIGS	7	/* saw exp's digits */

#define FC_DIG		0
#define FC_DOT		1
#define FC_E		2
#define FC_SIGN		3

/* given transition,state do what action? */
static const uint8_t fp_do[4][NSTATE] = {
	{F_INT,F_INT,F_INT,
	 F_FRAC,F_FRAC,
	 F_EXP,F_EXP,F_EXP},	/* see digit */
	{F_NADA,F_NADA,F_NADA,
	 F_QUIT,F_QUIT,F_QUIT,F_QUIT,F_QUIT},	/* see '.' */
	{F_QUIT,F_QUIT,
	 F_NADA,F_QUIT,F_NADA,
	 F_QUIT,F_QUIT,F_QUIT},	/* see e/E */
	{F_SIGN,F_QUIT,F_QUIT,F_QUIT,F_QUIT,
	 F_ESIGN,F_QUIT,F_QUIT}	/* see sign */
};
/* given transition,state what is new state? */
static const uint8_t fp_ns[4][NSTATE] = {
	{FS_DIGS,FS_DIGS,FS_DIGS,
	 FS_DD,FS_DD,
	 FS_EDIGS,FS_EDIGS,FS_EDIGS},	/* see digit */
	{FS_DOT,FS_DOT,FS_DD,
	 },	/* see '.' */
	{0,0,
	 FS_E,0,FS_E,
	},	/* see e/E */
	{FS_SIGNED,0,0,0,0,
	 FS_ESIGN,0,0}	/* see sign */
};
/* which states are valid terminators? */
static const uint8_t fp_sval[NSTATE] = {
	0,0,1,0,1,0,0,1
};

/* What a number can be made of: more digits than that make no difference */
#define FLEN	64

#endif

#ifdef __SIZEOF_LONG_LONG__
typedef unsigned long long num_t;
#else
typedef unsigned long num_t;
#endif

/* size: -2 char, -1 short, 0 int, 1 long, 2 long long */
static void putnum(void *p, num_t n, int size)
{
#ifdef __SIZEOF_LONG_LONG__
   if (size > 1)
      *(num_t *)p = n;
   else
#endif
   if (size > 0)
      *(long *)p = n;
   else if (size == 0)
      *(int *)p = n;
   else if (size == -1)
      *(short *)p = n;
   else
      *(char *)p = n;
}

int vfscanf(FILE *fp, const char *fmt, va_list ap)
{
   num_t n;
   int size, part = 0;
   int c, width, lval, cnt = 0, used = 0;
   int   store, neg, base, wide1, endnull, rngflag, c2;
   unsigned char *p;
   unsigned char delim[128], digits[17], *q;
#ifdef BUILD_LIBM
   int   fstate, trans, flen;
   char  fbuf[FLEN];
   double fx;
#endif

   if (!*fmt)
      return (0);

   c = next();
   while (c > 0)
   {
      store = 0;
      if (*fmt == '%')
      {
	 n = 0;
	 width = -1;
	 wide1 = 1;
	 base = 10;
	 size = part = 0;
	 store = 1;
	 endnull = 1;
	 neg = -1;

	 strcpy((char *)delim, "\011\012\013\014\015 ");
	 strcpy((char *)digits, "0123456789ABCDEF");

	 if (fmt[1] == '*')
	 {
	    endnull = store = 0;
	    ++fmt;
	 }

	 while (isdigit(*++fmt))/* width digit(s) */
	 {
	    if (width == -1)
	       width = 0;
	    wide1 = width = (width * 10) + (*fmt - '0');
	 }
	 --fmt;
       fmtnxt:
	 ++fmt;
	 switch (tolower(*fmt))	/* tolower() is a MACRO! */
	 {
	 case '*':
	    endnull = store = 0;
	    goto fmtnxt;

	 case 'l':		/* long data */
	    size++;
	    goto fmtnxt;
	 case 'h':		/* short data */
	    size--;
	    goto fmtnxt;
	 case 'j':		/* intmax_t */
	    size = 2;
	    goto fmtnxt;
	 case 'z':		/* size_t, ptrdiff_t */
	 case 't':
	    size = sizeof(size_t) > sizeof(int);
	    goto fmtnxt;

	 case 'n':		/* how much was read so far */
	    if (store)
	       putnum(va_arg(ap, void *), used - 1, size);
	    break;

	 case 'i':		/* any-base numeric */
	    base = 0;
	    goto numfmt;

	 case 'b':		/* unsigned binary */
	    base = 2;
	    goto numfmt;

	 case 'o':		/* unsigned octal */
	    base = 8;
	    goto numfmt;

	 case 'x':		/* unsigned hexadecimal */
	    base = 16;
	    goto numfmt;

	 case 'd':		/* SIGNED decimal */
	    neg = 0;
	    /* FALL-THRU */

	 case 'u':		/* unsigned decimal */
	  numfmt:skip();

	    if (isupper(*fmt) && *fmt != 'X')
	       size = 1;

	    /* part: something of it was there, so this is not the end of the input */
	    part = 0;
	    if (width && (c == '-' || c == '+'))
	    {
	       neg = c == '-';
	       part = 1;
	       width--;
	       c = next();
	    }
	    c2 = 0;		/* are there digits? */
	    if ((base == 0 || base == 16) && c == '0' && width)
	    {
	       part = c2 = 1;
	       width--;
	       c = next();
	       if ((c == 'x' || c == 'X') && width)
	       {
		  base = 16;
		  c2 = 0;
		  width--;
		  c = next();
	       }
	       else if (!base)
		  base = 8;
	    }
	    if (!base)
	       base = 10;
	    digits[base] = '\0';
	    while (width && c > 0 &&
		   (p = (unsigned char *)strchr((char *)digits, toupper(c))) != NULL)
	    {
	       n = (n * base) + (p - digits);
	       part = c2 = 1;
	       width--;
	       c = next();
	    }
	    if (!c2)
	       goto done;
	    if (store)
	    {
	       if (neg == 1)
		  n = -n;
	       putnum(va_arg(ap, void *), n, size);
	       ++cnt;
	    }
	    break;
#ifdef BUILD_LIBM
	 case 'e':		/* float */
	 case 'f':
	 case 'g':
	    skip();

	    /* a double only for %lf: here a long is no longer than an int */
	    lval = size > 0;

	    fstate = FS_INIT;
	    flen = 0;

	    while (c && width--)
	    {
	       if (c >= '0' && c <= '9')
		  trans = FC_DIG;
	       else if (c == '.')
		  trans = FC_DOT;
	       else if (c == '+' || c == '-')
		  trans = FC_SIGN;
	       else if (tolower(c) == 'e')
		  trans = FC_E;
	       else
		  goto fdone;

	       if (fp_do[trans][fstate] == F_QUIT)
		  goto fdone;
	       if (flen < FLEN - 1)
		  fbuf[flen++] = c;
	       fstate = fp_ns[trans][fstate];
	       if ((c = next()) < 1)
		  break;
	    }

	  fdone:
	    if (!fp_sval[fstate]) {
	       part = flen;
	       goto done;
	    }
	    if (store)
	    {
	       fbuf[flen] = 0;
	       fx = strtod(fbuf, NULL);
	       if (lval)
		  *va_arg(ap, double *) = fx;
	       else
		  *va_arg(ap, float *) = fx;
	       ++cnt;
	    }
	    break;
#endif
	 case 'c':		/* character data */
	    width = wide1;
	    lval = endnull = 0;
	    delim[0] = '\0';
	    goto strproc;

	 case '[':		/* string w/ delimiter set */

	    /* get delimiters */
	    p = delim;

	    if (*++fmt == '^')
	    {
	       fmt++;
	       lval = 0;
	    }
	    else
	       lval = 1;

	    rngflag = 2;
	    if ((*fmt == ']') || (*fmt == '-'))
	    {
	       *p++ = *fmt++;
	       rngflag = 0;
	    }

	    while (*fmt != ']')
	    {
	       if (*fmt == '\0')
		  goto done;
	       switch (rngflag)
	       {
	       case 1:
		  c2 = *(p - 2);
		  if (c2 <= *fmt)
		  {
		     p -= 2;
		     while (c2 < *fmt)
			*p++ = c2++;
		     rngflag = 2;
		     break;
		  }
		  /* fall thru intentional */

	       case 0:
		  rngflag = (*fmt == '-');
		  break;

	       case 2:
		  rngflag = 0;
	       }

	       *p++ = *fmt++;
	    }

	    *p = '\0';
	    goto strproc;

	 case 's':		/* string data */
	    lval = 0;
	    skip();
	  strproc:
	    /* process string */
	    p = store ? va_arg(ap, unsigned char *) : NULL;

	    /* if the 1st char fails, match fails */
	    if (width)
	    {
	       q = ((unsigned char *)
		    strchr((char *)delim, c));
	       if ((c < 1) || lval == (q==0))
	       {
		  if (endnull)
		     *p = '\0';
		  goto done;
	       }
	    }

	    for (;;)		/* FOREVER */
	    {
	       if (store)
		  *p++ = c;
	       c = next();
	       if (--width == 0 || c < 1)
		  break;

	       q = ((unsigned char *)
		    strchr((char *)delim, c));
	       if (lval == (q==0))
	          break;
	    }

	    /* %c wants all of them */
	    if (tolower(*fmt) == 'c' && width > 0)
	       goto done;
	    if (store)
	    {
	       if (endnull)
		  *p = '\0';
	       ++cnt;
	    }
	    break;

	 case '\0':		/* early EOS */
	    --fmt;
	    /* FALL THRU */

	 default:
	    goto cmatch;
	 }
      }
      else if (isspace(*fmt))	/* skip whitespace */
      {
	 while (isspace(c))
	    c = next();
      }
      else
      {				/* normal match char */
       cmatch:
	 if (c != *fmt)
	    break;
	 c = next();
      }

      if (!*++fmt)
	 break;
   }
   /* A %n is also good at the end of the input */
   if (c < 1) {
      while (isspace(*fmt))
	 fmt++;
      if (fmt[0] == '%' && fmt[1] == 'n')
	 *va_arg(ap, int*) = used - 1;
   }

 done:				/* end of scan */
   if ((c < 1) && (cnt == 0) && !part)	/* a string ends with 0 */
      return (EOF);

   if( c != EOF )
      ungetc(c, fp);
   return (cnt);
}


