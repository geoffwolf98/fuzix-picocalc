#include <stdlib.h>
#include <string.h>

/* The list of the environment, when it is one of ours: at first it is on the stack */
static char **ours;
static size_t room;

/* "NAME=value" becomes part of the environment as it is */
int __putenv(char *entry, size_t namelen)
{
	char **p, **list;
	size_t n = 0;

	for (p = environ; p && *p; p++, n++)
		if (!strncmp(*p, entry, namelen) && (*p)[namelen] == '=') {
			*p = entry;
			return 0;
		}
	if (environ != ours || n + 2 > room) {
		list = malloc((n + 8) * sizeof(char *));
		if (list == NULL)
			return -1;
		if (n)
			memcpy(list, environ, n * sizeof(char *));
		free(ours);
		environ = ours = list;
		room = n + 8;
	}
	environ[n] = entry;
	environ[n + 1] = NULL;
	return 0;
}

int putenv(char *var)
{
	char *p = strchr(var, '=');

	if (p == NULL)
		return unsetenv(var);
	return __putenv(var, p - var);
}
