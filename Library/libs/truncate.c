#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

int truncate(const char *name, off_t size)
{
	int fd = open(name, O_WRONLY), r, err;

	if (fd == -1)
		return -1;
	r = ftruncate(fd, size);
	err = errno;
	close(fd);
	if (r)
		errno = err;
	return r;
}
