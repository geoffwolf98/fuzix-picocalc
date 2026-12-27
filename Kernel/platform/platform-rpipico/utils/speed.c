/* speed: show or set the clock of the processor */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

int main(int argc, char *argv[])
{
	int fd, mhz = 0;

	if (argc == 2)
		mhz = strcmp(argv[1], "150") == 0 ? 150 : strcmp(argv[1], "200") == 0 ? 200 : -1;
	if (argc > 2 || mhz == -1) {
		fputs("usage: speed [150|200]\n", stderr);
		return 1;
	}
	fd = open("/dev/sys", O_RDONLY);
	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	mhz = ioctl(fd, PICOIOC_SPEED, mhz);
	if (mhz == -1) {
		fprintf(stderr, "speed: %s\n",
			errno == EPERM ? "only root can change it" :
			errno == EBUSY ? "the network is busy, try again" :
			errno == EIO ? "the memory chips do not work at 200 MHz here, so it is 150 again" :
			strerror(errno));
		return 1;
	}
	printf("%d MHz\n", mhz);
	return 0;
}
