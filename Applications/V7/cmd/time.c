/* time: how long a command takes, to a hundredth of a second */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/times.h>

static char buf[128];
static char *bp = buf;
static long ticks;

/* No printf: that is most of a small program */
static void digits(long v, int n)
{
	if (n > 1 || v >= 10)
		digits(v / 10, n - 1);
	*bp++ = '0' + v % 10;
}

static void line(const char *name, clock_t t)
{
	long s = t / ticks, h = s / 3600;
	char *start;

	while (*name)
		*bp++ = *name++;
	start = bp;
	if (h) {
		digits(h, 1);
		*bp++ = ':';
	}
	if (s >= 60) {
		digits(s / 60 % 60, h ? 2 : 1);
		*bp++ = ':';
	}
	digits(s % 60, s >= 60 ? 2 : 1);
	*bp++ = '.';
	digits(t % ticks * 100 / ticks, 2);
	/* All of them end in the same place */
	h = 12 - (bp - start);
	if (h > 0) {
		memmove(start + h, start, bp - start);
		memset(start, ' ', h);
		bp += h;
	}
	*bp++ = '\n';
}

int main(int argc, char *argv[])
{
	struct tms before, after;
	int status = 0;
	pid_t p, w;

	if (argc <= 1)
		return 0;
	ticks = sysconf(_SC_CLK_TCK);
	times(&before);
	p = fork();
	if (p == -1) {
		perror("time");
		return 1;
	}
	if (p == 0) {
		execvp(argv[1], argv + 1);
		perror(argv[1]);
		_exit(127);
	}
	signal(SIGINT, SIG_IGN);
	signal(SIGQUIT, SIG_IGN);
	while ((w = wait(&status)) != p && w != -1);
	times(&after);
	if (WIFSIGNALED(status))
		write(2, "Command terminated abnormally.\n", 31);
	*bp++ = '\n';
	line("real", after.tms_etime - before.tms_etime);
	line("user", after.tms_cutime - before.tms_cutime);
	line("sys ", after.tms_cstime - before.tms_cstime);
	write(2, buf, bp - buf);
	return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}
