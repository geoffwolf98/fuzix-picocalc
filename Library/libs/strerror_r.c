#include <string.h>
#include <errno.h>

int strerror_r(int err, char *buf, size_t size)
{
	return strlcpy(buf, strerror(err), size) < size ? 0 : ERANGE;
}
