/* sdspeed: show or set the clock of the SD card */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

static int ask(int what)
{
	int r = ioctl(0, PICOIOC_SDSPEED, what);
	int fd;

	if (r == -1) {
		/* From /etc/rc there may be no terminal of our own */
		fd = open("/dev/tty1", O_RDWR | O_NOCTTY);
		if (fd != -1) {
			r = ioctl(fd, PICOIOC_SDSPEED, what);
			close(fd);
		}
	}
	return r;
}

int main(int argc, char *argv[])
{
	int mhz;

	if (argc > 2 || (argc == 2 && ((mhz = atoi(argv[1])) < 1 || mhz > 25))) {
		fputs("usage: sdspeed [1 to 25]\n", stderr);
		return 1;
	}
	if (argc == 2 && ask(mhz) == -1) {
		perror("sdspeed");
		return 1;
	}
	mhz = ask(SDSPEED_GET);
	if (mhz == -1) {
		perror("sdspeed");
		return 1;
	}
	printf("%d MHz, %d errors put right\n", mhz, ask(SDSPEED_ERRORS));
	return 0;
}
