/* picoctl: which version this is, and restart to load a new kernel over USB */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include "../pico_ioctl.h"

static int version(void)
{
	struct utsname u;
	char line[128];
	FILE *f;

	if (uname(&u) == 0)
		printf("kernel: %s, FUZIX %s\n", u.version[0] ? u.version : "before 1.1", u.release);
	f = fopen("/etc/release", "r");
	if (f == NULL) {
		puts("image:  before 1.1, it has no /etc/release");
		return 0;
	}
	while (fgets(line, sizeof(line), f))
		fputs(line, stdout);
	fclose(f);
	return 0;
}

static int flash(void)
{
	int fd = open("/dev/sys", O_RDWR, 0);

	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	sync();
	if (ioctl(fd, PICOIOC_FLASH) != 0) {
		perror("picoctl");
		return 1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 2 && strcmp(argv[1], "version") == 0)
		return version();
	if (argc == 2 && strcmp(argv[1], "flash") == 0)
		return flash();
	puts("usage: picoctl command\n"
		"\tversion\tshow the version of the kernel and of FUZIX.IMG\n"
		"\tflash\trestart as a USB drive, to copy a new kernel to it");
	return argc != 1 && strcmp(argv[1], "--help") != 0;
}
