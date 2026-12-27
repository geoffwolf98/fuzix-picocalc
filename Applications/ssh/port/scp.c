/* What scp needs besides the library */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

/* As in port.c: the stack grows down into this. Each level of folders takes
   about 2.5 kB */
char ssh_more_stack[12288] __attribute__((common, aligned(8)));

int vasprintf(char **to, const char *format, va_list list)
{
	va_list again;
	int n;

	va_copy(again, list);
	n = vsnprintf(NULL, 0, format, again);
	va_end(again);
	*to = n < 0 ? NULL : malloc(n + 1);
	return *to ? vsnprintf(*to, n + 1, format, list) : -1;
}
