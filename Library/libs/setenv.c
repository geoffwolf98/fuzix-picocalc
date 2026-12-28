#include <stdlib.h>
#include <string.h>
#include <errno.h>

extern int __putenv(char *entry, size_t namelen);

int setenv(const char *name, const char *value, int replace)
{
	size_t len = strlen(name), vlen;
	char *p;

	if (!len || strchr(name, '=')) {
		errno = EINVAL;
		return -1;
	}
	if (!replace && getenv(name))
		return 0;
	vlen = strlen(value) + 1;
	p = malloc(len + 1 + vlen);
	if (p == NULL)
		return -1;
	memcpy(p, name, len);
	p[len] = '=';
	memcpy(p + len + 1, value, vlen);
	/* What was there may be of somebody else, so it can not be given back */
	if (__putenv(p, len)) {
		free(p);
		return -1;
	}
	return 0;
}

int unsetenv(const char *name)
{
	char **from, **to;
	size_t len = strlen(name);

	if (!len || strchr(name, '=')) {
		errno = EINVAL;
		return -1;
	}
	if (environ == NULL)
		return 0;
	for (from = to = environ; *from; from++)
		if (strncmp(*from, name, len) || (*from)[len] != '=')
			*to++ = *from;
	*to = NULL;
	return 0;
}

int clearenv(void)
{
	if (environ)
		*environ = NULL;
	return 0;
}
