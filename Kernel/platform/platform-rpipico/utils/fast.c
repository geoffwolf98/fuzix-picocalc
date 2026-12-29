/* fast: run a program from memory that is otherwise run from the flash */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include "../pico_ioctl.h"

#define LIST "/etc/fast"

static int fd;

static int ask(const char *name, int what)
{
	struct fast_program f;

	memset(&f, 0, sizeof(f));
	if (strlen(name) >= sizeof(f.name)) {
		errno = ENOENT;
		return -1;
	}
	strcpy(f.name, name);
	f.what = what;
	return ioctl(fd, PICOIOC_FAST, &f);
}

static int failed(const char *name)
{
	if (errno == ENOENT)
		fprintf(stderr, "fast: %s is not in the flash, so it runs from memory already.\n"
			"What is there: fast\n", name);
	else if (errno == EPERM)
		fputs("fast: only root can set this. For one start: fast PROGRAM\n", stderr);
	else if (errno == ENODEV || errno == EINVAL || errno == ENOTTY)
		fputs("fast: not in this kernel\n", stderr);
	else
		perror("fast");
	return 1;
}

/* All of those in the flash, "name" or "kB name" */
static int each(int show, FILE *out)
{
	struct flash_line l;
	char name[17];
	int n = 0, on;

	memset(&l, 0, sizeof(l));
	for (l.index = 0; ioctl(fd, PICOIOC_FLASH_LINE, &l) == 0; l.index++) {
		memcpy(name, l.name, 16);
		name[16] = 0;
		on = ask(name, FAST_ASK);
		if (on == -1)
			return -1;
		if (on == show) {
			if (out)
				fprintf(out, "%s\n", name);
			else
				printf("%5lu KB  %s\n", (unsigned long)(l.code + 1023) / 1024, name);
			n++;
		}
	}
	return n;
}

static int show(void)
{
	int n;

	puts("Always from memory, which takes so much more of it:");
	n = each(FAST_ON, NULL);
	if (n == -1)
		return failed("");
	if (!n)
		puts("         none");
	puts("From the flash:");
	each(FAST_OFF, NULL);
	return 0;
}

/* The old list stays until the new one is complete */
static int save(void)
{
	FILE *f;
	int bad;

	umask(022);
	f = fopen(LIST ".new", "w");
	if (f) {
		bad = each(FAST_ON, f) == -1 || ferror(f);
		if (fclose(f) == 0 && !bad && rename(LIST ".new", LIST) == 0) {
			sync();
			return 0;
		}
	}
	perror("fast: " LIST);
	return 1;
}

static int set(char *argv[], int what)
{
	int bad = 0;

	for (; *argv; argv++)
		if (ask(*argv, what) == -1)
			bad |= failed(*argv);
		else
			printf("%s: from %s\n", *argv, what == FAST_ON ? "memory" : "the flash");
	return save() | bad;
}

/* For /etc/rc. Names of another release do no harm */
static int boot(void)
{
	char line[80];
	FILE *f = fopen(LIST, "r");

	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, " \t\r\n")] = 0;
		if (*line && *line != '#')
			ask(line, FAST_ON);
	}
	fclose(f);
	return 0;
}

int main(int argc, char *argv[])
{
	fd = open("/dev/sys", O_RDONLY);
	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	if (argc == 1)
		return show();
	if (argc == 2 && !strcmp(argv[1], "boot"))
		return boot();
	if (argc > 2 && !strcmp(argv[1], "on"))
		return set(argv + 2, FAST_ON);
	if (argc > 2 && !strcmp(argv[1], "off"))
		return set(argv + 2, FAST_OFF);
	if (argv[1][0] == '-' || !strcmp(argv[1], "on") || !strcmp(argv[1], "off")) {
		fputs("usage: fast [PROGRAM [argument...]]\n       fast on|off PROGRAM...\n", stderr);
		return 1;
	}
	if (ioctl(fd, PICOIOC_FAST, 0) == -1)
		return failed("");
	close(fd);
	execvp(argv[1], argv + 1);
	if (errno == ENOEXEC)
		fprintf(stderr, "fast: %s is not a program. For a script: fast sh %s\n", argv[1], argv[1]);
	else
		fprintf(stderr, "fast: %s: %s\n", argv[1], strerror(errno));
	return errno == ENOENT ? 127 : 126;
}
