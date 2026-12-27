/* picoctl: which version this is, and restart to load a new kernel over USB */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include "../pico_ioctl.h"

/* The firmware of the chip that has the keyboard and the battery */
static void keyboard(void)
{
	int i, r = -1, fd = open("/dev/tty1", O_RDWR | O_NOCTTY);

	if (fd == -1)
		return;
	for (i = 0; r == -1 && i < 20; i++) {
		if (i % 10 == 0 && ioctl(fd, PICOIOC_BATTERY, KEYBOARD_ASK) == -1)
			break;
		usleep(100000L);
		r = ioctl(fd, PICOIOC_BATTERY, KEYBOARD_GET);
	}
	close(fd);
	if (r == -1)
		puts("keyboard chip: no answer");
	else if (r == 0)
		puts("keyboard chip: firmware older than 1.6");
	else
		printf("keyboard chip: firmware %d.%d\n", r >> 4, r & 15);
}

static int version(void)
{
	struct utsname u;
	char line[128];
	FILE *f;

	if (uname(&u) == 0)
		printf("kernel: %s, FUZIX %s\n", u.version[0] ? u.version : "before 1.1", u.release);
	fflush(stdout);
	keyboard();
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

/* Those with their code in the flash */
static int programs(void)
{
	struct flash_line l;
	int fd = open("/dev/sys", O_RDONLY, 0);
	uint32_t code = 0;

	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	for (l.index = 0; ioctl(fd, PICOIOC_FLASH_LINE, &l) == 0; l.index++) {
		if (l.index == 0)
			puts("program          in flash  memory  started");
		l.name[15] = 0;
		printf("%-16s %6luk %6luk %8lu\n", l.name, (unsigned long)(l.code + 1023) / 1024,
			(unsigned long)(l.memory + 1023) / 1024, (unsigned long)l.starts);
		code += l.code;
	}
	if (l.index == 0)
		puts("no programs in the flash");
	else
		printf("%lu programs, %luk\n", (unsigned long)l.index, (unsigned long)(code + 1023) / 1024);
	return 0;
}

static int flash(void)
{
	int fd = open("/dev/sys", O_RDONLY, 0);
	char answer[16];

	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	if (geteuid() != 0) {
		fputs("picoctl: only root can do this\n", stderr);
		return 1;
	}
	fputs("This stops FUZIX, and the Pico waits as a USB drive for a new kernel.\n"
	      "The screen and Wi-Fi are off until then. Go on? (y/n) ", stdout);
	fflush(stdout);
	if (!fgets(answer, sizeof(answer), stdin) || (answer[0] != 'y' && answer[0] != 'Y')) {
		puts("Nothing done.");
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
	if (argc == 2 && strcmp(argv[1], "programs") == 0)
		return programs();
	puts("usage: picoctl command\n"
		"\tversion\tshow the version of the kernel, the keyboard chip and FUZIX.IMG\n"
		"\tprograms\tlist the programs that run from the flash\n"
		"\tflash\trestart as a USB drive, to copy a new kernel to it");
	return argc != 1 && strcmp(argv[1], "--help") != 0;
}
