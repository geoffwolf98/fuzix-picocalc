#include <stdlib.h>
#include <string.h>

extern char **__argv;
static const char *name;

static const char *last_part(const char *s)
{
	const char *p = strrchr(s, '/');

	return p ? p + 1 : s;
}

const char *getprogname(void)
{
	if (name == NULL)
		name = last_part(__argv && __argv[0] ? __argv[0] : "?");
	return name;
}

void setprogname(const char *s)
{
	name = last_part(s);
}
