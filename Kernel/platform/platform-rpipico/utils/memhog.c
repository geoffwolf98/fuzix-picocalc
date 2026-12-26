/* memhog: a program that takes all the memory it can get, to see that FUZIX
 * survives it. What it got is written, and read again until the time is over. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sys/wait.h>

#define WORDS 1000		/* with malloc's own part just under 4 KB */

struct piece {
	struct piece *next;
	unsigned long word[WORDS];
};

static void usage(void)
{
	fputs("usage: memhog [-n programs] [-t seconds, 0 is for ever]\n", stderr);
	exit(1);
}

/* One line in one go, as there may be many of us */
static void say(const char *what, unsigned kb)
{
	char s[80];

	sprintf(s, "memhog %d: %u KB%s\n", getpid(), kb, what);
	write(1, s, strlen(s));
}

static int hog(long secs)
{
	struct piece *all = NULL, *p;
	unsigned long seed = (unsigned long)getpid() * 2654435761UL;
	unsigned n = 0, kb;
	time_t start, now;
	int i;

	time(&start);
	while ((p = malloc(sizeof(*p))) != NULL) {
		p->next = all;
		for (i = 0; i < WORDS; i++)
			p->word[i] = seed ^ (unsigned long)&p->word[i];
		all = p;
		n++;
	}
	kb = (unsigned long)n * sizeof(*p) / 1024;
	say(", and no more to be had", kb);
	do {
		for (p = all; p; p = p->next)
			for (i = 0; i < WORDS; i++)
				if (p->word[i] != (seed ^ (unsigned long)&p->word[i])) {
					say(": THE MEMORY HAS CHANGED", kb);
					return 2;
				}
		time(&now);
	} while (!secs || now - start < secs);
	return 0;
}

int main(int argc, char *argv[])
{
	long secs = 20;
	int n = 1, i, st, started = 0, bad = 0;
	pid_t pid;

	for (i = 1; i < argc; i += 2) {
		if (i + 1 >= argc || argv[i + 1][0] < '0' || argv[i + 1][0] > '9')
			usage();
		if (!strcmp(argv[i], "-n"))
			n = atoi(argv[i + 1]);
		else if (!strcmp(argv[i], "-t"))
			secs = atol(argv[i + 1]);
		else
			usage();
	}
	if (n < 1)
		usage();
	for (i = 0; i < n; i++) {
		pid = fork();
		if (pid == 0)
			_exit(hog(secs));
		if (pid == -1) {
			printf("memhog: only %d could be started: %s\n", i, strerror(errno));
			fflush(stdout);
			break;
		}
		started++;
	}
	for (i = 0; i < started; i++) {
		while ((pid = wait(&st)) == -1 && errno == EINTR);
		if (pid == -1)
			break;
		if (st) {
			printf("memhog %d ended badly: %x\n", pid, st);
			bad = 1;
		}
	}
	puts(!started || bad ? "FAILED" : "All of the memory stayed as it was");
	return !started || bad;
}
