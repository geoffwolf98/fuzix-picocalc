/* fuser: which processes have a file open, or are in a directory */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

int main(int argc, char *argv[])
{
	struct open_line l;
	struct stat s;
	int fd, c, disk = 0, end = 0, names = 0, any = 0, bad = 0;
	uint16_t before;
	uint32_t from;

	while ((c = getopt(argc, argv, "kmv")) != -1)
		switch (c) {
		case 'k': end = 1; break;
		case 'm': disk = 1; break;
		case 'v': names = 1; break;
		default: optind = argc;
		}
	if (optind >= argc) {
		fputs("usage: fuser [-kmv] file ...\n"
			"\t-k\tkill them\n"
			"\t-m\tall files on the same disk\n"
			"\t-v\ttheir names too\n", stderr);
		return 1;
	}
	fd = open("/dev/sys", O_RDWR);
	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	for (; optind < argc; optind++) {
		uint16_t dev;

		if (stat(argv[optind], &s)) {
			perror(argv[optind]);
			bad = 1;
			continue;
		}
		dev = S_ISBLK(s.st_mode) && disk ? s.st_rdev : s.st_dev;
		fprintf(stderr, "%s:", argv[optind]);
		fflush(stderr);
		before = 0;
		for (l.index = 0; ioctl(fd, PICOIOC_OPEN_LINE, &l) == 0; l.index++) {
			/* A pipe or a socket is not on a disk, whatever its number */
			c = l.mode & S_IFMT;
			if (l.dev != dev || (!disk && l.ino != s.st_ino) ||
				(c != S_IFREG && c != S_IFDIR && c != S_IFCHR && c != S_IFBLK && c != S_IFIFO) ||
				l.pid == before)
				continue;
			before = l.pid;
			any = 1;
			printf(" %u", l.pid);
			fflush(stdout);
			if (l.file < 0)
				fputs("c", stderr);
			if (names)
				fprintf(stderr, "(%.8s)", l.name);
			from = l.index;
			if (end && l.pid != getpid() && l.pid != 1 && kill(l.pid, SIGKILL))
				perror(" kill");
			l.index = from | 31;	/* the next process */
		}
		c = errno;
		fflush(stdout);
		fputc('\n', stderr);
		if (c != ENOENT) {
			fprintf(stderr, "fuser: %s\n", c == EPERM ? "only root can do this" : strerror(c));
			return 1;
		}
	}
	return bad || !any;
}
