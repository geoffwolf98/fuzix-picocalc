/* lsof: which program has which file open */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

#define MOST	96	/* the kernel has room for 60 different ones */
static struct { uint16_t dev, ino; char *name; } want[MOST];
static int wants, missing;

static void add(uint16_t dev, uint16_t ino)
{
	int i;

	for (i = 0; i < wants; i++)
		if (want[i].dev == dev && want[i].ino == ino)
			return;
	if (wants < MOST) {
		want[wants].dev = dev;
		want[wants++].ino = ino;
		missing++;
	}
}

static char *join(const char *dir, const char *name)
{
	char *p = malloc(strlen(dir) + strlen(name) + 2);

	if (!p) {
		fputs("lsof: out of memory\n", stderr);
		exit(1);
	}
	strcpy(p, dir);
	if (dir[1])
		strcat(p, "/");
	return strcat(p, name);
}

static void found(uint16_t dev, uint16_t ino, const char *dir, const char *name)
{
	int i;

	for (i = 0; i < wants; i++)
		if (!want[i].name && want[i].dev == dev && want[i].ino == ino) {
			want[i].name = join(dir, name);
			missing--;
		}
}

/* The kernel knows files only by number, so look for the names on the disks. A
   directory has a link for each one in it: with those found, the other entries
   are files, and there is no need to look at them. */
struct dir { struct dir *next; char name[1]; };

static void names(void)
{
	struct dir *first, *end, *d;
	struct dirent *e;
	struct stat s;
	DIR *p;

	first = end = calloc(1, sizeof(*d) + 1);
	strcpy(first->name, "/");
	if (stat("/", &s) == 0)
		found(s.st_dev, s.st_ino, "/", "");
	for (; first && missing; first = d) {
		int inside;
		uint16_t dev;

		p = NULL;
		if (stat(first->name, &s) == 0)
			p = opendir(first->name);
		dev = s.st_dev;
		inside = s.st_nlink - 2;
		while (p && missing && (e = readdir(p)) != NULL) {
			if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
				continue;
			found(dev, e->d_ino, first->name, e->d_name);
			if (inside > 0) {
				char *n = join(first->name, e->d_name);
				if (stat(n, &s) == 0 && S_ISDIR(s.st_mode)) {
					inside--;
					found(s.st_dev, s.st_ino, first->name, e->d_name);
					d = calloc(1, sizeof(*d) + strlen(n));
					if (d) {
						strcpy(d->name, n);
						end->next = d;
						end = d;
					}
				}
				free(n);
			}
		}
		if (p)
			closedir(p);
		d = first->next;
		free(first);
	}
}

static const char *type(uint16_t mode)
{
	switch (mode & S_IFMT) {
	case S_IFREG: return "file";
	case S_IFDIR: return "dir";
	case S_IFCHR: return "char";
	case S_IFBLK: return "block";
	case S_IFIFO: return "pipe";
	}
	return "socket";
}

static struct { uint16_t dev, ino; } only[16];
static int onlys, pid, quick;

static int wanted(const struct open_line *l)
{
	int i;

	if (pid && l->pid != pid)
		return 0;
	for (i = 0; i < onlys; i++)
		if (only[i].dev == l->dev && only[i].ino == l->ino)
			return 1;
	return onlys == 0;
}

int main(int argc, char *argv[])
{
	struct open_line l;
	struct stat s;
	int fd, c, i, n = 0, bad = 0;

	while ((c = getopt(argc, argv, "np:")) != -1)
		switch (c) {
		case 'n': quick = 1; break;
		case 'p': pid = atoi(optarg); break;
		default:
			fputs("usage: lsof [-n] [-p pid] [file ...]\n", stderr);
			return 1;
		}
	for (; optind < argc; optind++) {
		if (stat(argv[optind], &s)) {
			perror(argv[optind]);
			bad = 1;
		} else if (onlys < 16) {
			only[onlys].dev = s.st_dev;
			only[onlys++].ino = s.st_ino;
		}
	}
	if (bad && !onlys)
		return 1;
	fd = open("/dev/sys", O_RDWR);
	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	for (l.index = 0; ioctl(fd, PICOIOC_OPEN_LINE, &l) == 0; l.index++)
		if (wanted(&l) && ((l.mode & S_IFMT) == S_IFREG || (l.mode & S_IFMT) == S_IFDIR ||
			(l.mode & S_IFMT) == S_IFCHR || (l.mode & S_IFMT) == S_IFBLK))
			add(l.dev, l.ino);
	if (errno != ENOENT) {
		fprintf(stderr, "lsof: %s\n", errno == EPERM ? "only root can do this" : strerror(errno));
		return 1;
	}
	if (!quick)
		names();
	for (l.index = 0; ioctl(fd, PICOIOC_OPEN_LINE, &l) == 0; l.index++) {
		char file[8];

		if (!wanted(&l))
			continue;
		if (n++ == 0)
			puts("COMMAND    PID FILE TYPE      SIZE NAME");
		if (l.file < 0)
			strcpy(file, "cwd");
		else
			sprintf(file, "%d%c", l.file, "rwu?"[l.access & 3]);
		printf("%-8.8s %5u %-4s %-6s ", l.name, l.pid, file, type(l.mode));
		if ((l.mode & S_IFMT) == S_IFREG || (l.mode & S_IFMT) == S_IFDIR || (l.mode & S_IFMT) == S_IFIFO)
			printf("%7lu ", (unsigned long)l.size);
		else
			printf("%7s ", "");
		for (i = 0; i < wants && (want[i].dev != l.dev || want[i].ino != l.ino); i++);
		if (i < wants && want[i].name)
			puts(want[i].name);
		else if (i < wants || (l.mode & S_IFMT) == S_IFIFO)
			printf("number %u on %u,%u%s\n", l.ino, l.dev >> 8, l.dev & 255,
				i < wants && !quick ? " (removed?)" : "");
		else
			putchar('\n');
	}
	return bad || n == 0;
}
