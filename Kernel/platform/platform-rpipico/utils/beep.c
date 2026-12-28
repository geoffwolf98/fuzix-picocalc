/* beep: make a sound, or turn the beep for each key on or off */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

static int beep(int what)
{
	int r = ioctl(0, PICOIOC_BEEP, what);
	int fd;

	if (r == -1) {
		/* Input may come from a file, and from /etc/rc there may be no
		   terminal of our own */
		fd = open("/dev/tty", O_RDWR | O_NOCTTY);
		if (fd == -1)
			fd = open("/dev/tty1", O_RDWR | O_NOCTTY);
		if (fd != -1) {
			r = ioctl(fd, PICOIOC_BEEP, what);
			close(fd);
		}
	}
	if (r == -1)
		fputs("beep: this is not the PicoCalc keyboard\n", stderr);
	return r;
}

int main(int argc, char *argv[])
{
	int r;

	if (argc == 1)
		return beep(BEEP_ONCE) == -1;
	if (argc == 2) {
		if (!strcmp(argv[1], "on"))
			return beep(BEEP_ON) == -1;
		if (!strcmp(argv[1], "off"))
			return beep(BEEP_OFF) == -1;
		if (!strcmp(argv[1], "status")) {
			r = beep(BEEP_STATE);
			if (r != -1)
				puts(r ? "on" : "off");
			return r == -1;
		}
	}
	fputs("usage: beep [on|off|status]\n", stderr);
	return 1;
}
