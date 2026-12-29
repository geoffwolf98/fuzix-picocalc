#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>

char *mkdtemp(char *name)
{
	static uint16_t count;
	size_t n = strlen(name);
	uint32_t v;
	uint8_t i, tries;
	char *p;

	if (n < 6 || strcmp(name + n - 6, "XXXXXX")) {
		errno = EINVAL;
		return NULL;
	}
	/* mkdir() makes sure that it is ours, this only that it is soon found */
	for (tries = 0; tries < 100; tries++) {
		v = (uint32_t)time(NULL) * 31 + (uint32_t)getpid() * 7919 + count++ * 104729UL;
		for (p = name + n - 6, i = 0; i < 6; i++, v >>= 5)
			*p++ = "abcdefghijklmnopqrstuvwxyz234567"[v & 31];
		if (mkdir(name, 0700) == 0)
			return name;
		if (errno != EEXIST)
			break;
	}
	return NULL;
}
