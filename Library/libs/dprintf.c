#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <unistd.h>

int vdprintf(int fd, const char *fmt, va_list ap)
{
	va_list again;
	char *p;
	int n, done = 0, k;

	va_copy(again, ap);
	n = vsnprintf(NULL, 0, fmt, again);
	va_end(again);
	if (n < 0 || (p = malloc(n + 1)) == NULL)
		return -1;
	vsnprintf(p, n + 1, fmt, ap);
	while (done < n) {
		k = write(fd, p + done, n - done);
		if (k <= 0) {
			n = -1;
			break;
		}
		done += k;
	}
	free(p);
	return n;
}

int dprintf(int fd, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vdprintf(fd, fmt, ap);
	va_end(ap);
	return n;
}
