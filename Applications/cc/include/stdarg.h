/* Arguments are in memory one after the other, a double at a multiple of 8 */
#ifndef _STDARG_H
#define _STDARG_H
typedef char *va_list;
#define __va_size(t)	(sizeof(t) + 3 & ~3)
#define __va_align(t)	(sizeof(t) == 8 ? 7 : 3)
#define va_start(ap, last)	((ap) = (char *)&(last) + __va_size(last))
#define va_arg(ap, t)	(*(t *)((ap = (char *)(((unsigned)ap + __va_align(t) & ~__va_align(t)) + __va_size(t))) - __va_size(t)))
#define va_copy(to, from)	((to) = (from))
#define va_end(ap)	((void)0)
#endif
