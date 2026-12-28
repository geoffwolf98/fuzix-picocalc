/* The ones of the exec family that are given an environment */
#include <unistd.h>
#include <stdio.h>
#include <paths.h>
#include <stdarg.h>
#include <errno.h>

#define MOST 64

int execvpe(const char *path, char *const argv[], char *const envp[])
{
	static char name[PATHLEN + 1];

	return execve(_findPath(name, path), argv, envp);
}

/* The environment comes after the NULL that ends the arguments */
static int collect(const char **arg, const char *arg0, va_list ap, char *const **envp)
{
	int n = 0;

	arg[0] = arg0;
	while (arg[n]) {
		if (++n == MOST) {
			errno = E2BIG;
			return -1;
		}
		arg[n] = va_arg(ap, const char *);
	}
	*envp = va_arg(ap, char *const *);
	return 0;
}

int execle(const char *path, const char *arg0, ...)
{
	const char *arg[MOST];
	char *const *envp;
	va_list ap;
	int r;

	va_start(ap, arg0);
	r = collect(arg, arg0, ap, &envp);
	va_end(ap);
	return r ? r : execve(path, (char *const *)arg, envp);
}

int execlpe(const char *path, const char *arg0, ...)
{
	const char *arg[MOST];
	char *const *envp;
	va_list ap;
	int r;

	va_start(ap, arg0);
	r = collect(arg, arg0, ap, &envp);
	va_end(ap);
	return r ? r : execvpe(path, (char *const *)arg, envp);
}
