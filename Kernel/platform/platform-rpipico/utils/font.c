/* font: show or change the text size of the PicoCalc screen */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

int main(int argc, char *argv[])
{
	struct winsize w;
	int fd;

	if (argc == 2) {
		/* From /etc/rc there may be no terminal of our own */
		fd = open("/dev/tty1", O_RDWR | O_NOCTTY);
		if (isatty(0) && ioctl(0, PICOIOC_COLUMNS, atoi(argv[1])) == 0)
			return 0;
		if (fd != -1 && ioctl(fd, PICOIOC_COLUMNS, atoi(argv[1])) == 0)
			return 0;
		fputs("font: that is not one of the sizes, or this is not the PicoCalc screen\n", stderr);
	} else if (ioctl(1, TIOCGWINSZ, &w) == 0)
		printf("%d columns, %d lines\n", w.ws_col, w.ws_row);
	fputs("usage: font 32|40|53|64|80\n", stderr);
	return 1;
}
