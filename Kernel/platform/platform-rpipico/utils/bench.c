/*
 *	bench: how fast is the system? Each line is the work done in a second, so
 *	more is better. To compare kernels, and programs built in another way.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define MS 1500L		/* for each test */
#define FILE_ "/bench.tmp"

static char buf[4096];
static char name[40];
static int fd, p[2];

static long now(void)
{
	struct timespec t;

	if (clock_gettime(CLOCK_MONOTONIC, &t))
		return 0;
	return (long)(t.tv_sec % 100000L) * 1000 + t.tv_nsec / 1000000L;
}

/* Each does a little work and returns how much, or -1 */
static long calls(void)
{
	int i;

	for (i = 0; i < 100; i++)
		getppid();
	return 100;
}

static long pipes(void)
{
	return write(p[1], buf, 400) == 400 && read(p[0], buf, 400) == 400 ? 400 : -1;
}

static long forks(void)
{
	int st;
	pid_t k = fork();

	if (k == 0)
		_exit(0);
	return k != -1 && wait(&st) == k ? 1 : -1;
}

static long commands(void)
{
	int st;
	pid_t k = fork();

	if (k == 0) {
		execl("/bin/true", "true", (char *)NULL);
		_exit(1);
	}
	return k != -1 && wait(&st) == k && st == 0 ? 1 : -1;
}

static long files(void)
{
	int f = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0600);

	if (f == -1)
		return -1;
	close(f);
	return unlink(name) == 0 ? 1 : -1;
}

/* Up to 64 kB, again and again */
static long at;
static long writes(void)
{
	if (at == 65536L)
		at = lseek(fd, 0L, SEEK_SET);
	at += 4096;
	return write(fd, buf, 4096) == 4096 ? 4096 : -1;
}

static long reads(void)
{
	if (at == 65536L)
		at = lseek(fd, 0L, SEEK_SET);
	at += 4096;
	return read(fd, buf, 4096) == 4096 ? 4096 : -1;
}

static volatile unsigned long sink;
static long whole(void)
{
	unsigned long a = 12345, b = 0;
	int i;

	for (i = 1; i <= 1000; i++) {
		a = a * 1103515245UL + 12345;
		b += a / i + a % 10;
	}
	sink = b;
	return 1000;
}

static long decimals(void)
{
	volatile double x = 1;
	int i;

	for (i = 1; i <= 100; i++)
		x = x * 1.0001 + 1.0 / i;
	return 300;
}

static long memory(void)
{
	memcpy(buf, buf + 2048, 2048);
	return 2048;
}

static void run(const char *what, long (*f)(void), int kilo)
{
	long done = 0, n, start, t;

	printf("%-22s", what);
	fflush(stdout);
	start = now();
	do {
		n = f();
		if (n == -1) {
			puts("failed");
			return;
		}
		done += n;
	} while ((t = now() - start) < MS);
	/* done may be large, and long has 32 bits */
	n = done / t * 1000 + done % t * 1000 / t;
	if (kilo)
		printf("%8ld k\n", n / 1000);
	else
		printf("%8ld\n", n);
	fflush(stdout);
}

static void disk(const char *dir)
{
	char what[40];

	if (strlen(dir) + sizeof(FILE_) > sizeof(name))
		return;
	strcpy(name, dir);
	strcat(name, FILE_);
	sprintf(what, "files in %s", dir);
	run(what, files, 0);
	fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0600);
	if (fd == -1) {
		perror(name);
		return;
	}
	at = 0;
	sprintf(what, "write %s", dir);
	run(what, writes, 1);
	/* All of the file has to be there to read it */
	at = lseek(fd, 0L, SEEK_SET);
	while (at < 65536L && writes() != -1);
	sync();
	sprintf(what, "read %s", dir);
	run(what, reads, 1);
	close(fd);
	unlink(name);
}

int main(int argc, char *argv[])
{
	if (argc > 1) {
		fputs("usage: bench\n", stderr);
		return 1;
	}
	puts("in one second:");
	run("whole numbers", whole, 1);
	run("decimal numbers", decimals, 1);
	run("memory copied", memory, 1);
	run("system calls", calls, 1);
	if (pipe(p) == 0)
		run("through a pipe", pipes, 1);
	run("forks", forks, 0);
	run("commands", commands, 0);
	disk("/tmp");
	disk("/var/tmp");
	return 0;
}
