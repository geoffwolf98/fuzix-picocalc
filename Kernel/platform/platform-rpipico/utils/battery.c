/* battery: show how full the battery is */
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

int main(int argc, char *argv[])
{
	int fd = 0, r, i, left;

	if (argc > 1) {
		fputs("usage: battery\n", stderr);
		return 1;
	}
	if (ioctl(0, PICOIOC_BATTERY, BATTERY_ASK) == -1) {
		/* Input may come from a file */
		fd = open("/dev/tty", O_RDWR | O_NOCTTY);
		if (fd == -1)
			fd = open("/dev/tty1", O_RDWR | O_NOCTTY);
		if (fd == -1 || ioctl(fd, PICOIOC_BATTERY, BATTERY_ASK) == -1) {
			perror("battery");
			return 1;
		}
	}
	for (i = 0; i < 20; i++) {
		usleep(100000L);
		r = ioctl(fd, PICOIOC_BATTERY, BATTERY_GET);
		if (r != -1 || errno != EAGAIN)
			break;
		if (i == 9)	/* that one got lost */
			ioctl(fd, PICOIOC_BATTERY, BATTERY_ASK);
	}
	if (r == -1) {
		fputs("battery: no answer from the keyboard chip\n", stderr);
		return 1;
	}
	left = r & (BATTERY_CHARGING - 1);
	/* It says 0 without a battery, and until 20 seconds after power on */
	if (left == 0 || left > 100) {
		puts("battery: not known (no battery, or only just switched on)");
		return 1;
	}
	printf("%d%% left, %d%% used%s\n", left, 100 - left, r & BATTERY_CHARGING ? ", charging" : "");
	return 0;
}
