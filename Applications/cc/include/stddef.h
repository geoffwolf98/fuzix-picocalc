#ifndef _STDDEF_H
#define _STDDEF_H
#define _SIZE_T_DEFINED
typedef unsigned int	size_t;
typedef int		ptrdiff_t;
typedef unsigned char	wchar_t;
#ifndef NULL
#define NULL		((void *)0)
#endif
#define offsetof(s, m)	((size_t)&((s *)0)->m)
#endif
