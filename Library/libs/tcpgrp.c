#include <termios.h>
#include <sys/ioctl.h>
#include <syscalls.h>

/* Which group of processes the keys of a terminal go to */
int tcgetpgrp(int fd)
{
	int pgrp = 0;

	return ioctl(fd, TIOCGPGRP, &pgrp) ? -1 : pgrp;
}

int tcsetpgrp(int fd, int pgrp)
{
	return ioctl(fd, TIOCSPGRP, &pgrp);
}

/* No terminal here has such a thing as a break */
int tcsendbreak(int fd, int duration)
{
	return tcdrain(fd);
}
