/* top: show what is running, busiest first. Fits 40 columns. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <proc.h>
#include <syscalls.h>
#include <sys/ioctl.h>

#define MAXPROC 64

static struct { uint16_t pid; uint32_t used; } old[MAXPROC];
static struct p_tab_buffer buf[MAXPROC];
static uint32_t used[MAXPROC];
static uint16_t cpu[MAXPROC];		/* tenths of a percent */
static uint8_t order[MAXPROC];
static struct { struct _uzisysinfoblk i; char pad[128]; } uts;
static struct termios saved;
static const char states[] = "?RRSDTFZ?";

static void restore(void)
{
	tcsetattr(0, TCSANOW, &saved);
}

/* tenths of a second since boot */
static uint32_t now(void)
{
	__ktime_t t;
	_time(&t, 1);
	return t.low;
}

int main(int argc, char *argv[])
{
	struct termios t;
	struct winsize w;
	int fd = open("/dev/proc", O_RDONLY);
	int size, count, i, j, n, rows = 24, once = 0;
	uint32_t last = 0, time0;
	char c;

	if (argc > 1) {
		if (strcmp(argv[1], "-1")) {
			fputs("usage: top [-1]\n", stderr);
			return 1;
		}
		once = 1;
	}
	if (fd == -1 || ioctl(fd, 2, &size) || ioctl(fd, 1, &count) ||
	    size > (int)sizeof(buf[0])) {
		fputs("top: cannot read the process table\n", stderr);
		return 1;
	}
	if (count > MAXPROC)
		count = MAXPROC;
	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > 8)
		rows = w.ws_row;
	if (!once) {
		if (tcgetattr(0, &saved)) {
			perror("top");
			return 1;
		}
		atexit(restore);
		t = saved;
		t.c_lflag &= ~(ICANON | ECHO | ISIG);	/* ^C as a key: it must not end without restore() */
		t.c_cc[VMIN] = 0;
		t.c_cc[VTIME] = 20;	/* wait two seconds for a key */
		tcsetattr(0, TCSANOW, &t);
		fputs("\033[H\033[J", stdout);
	}
	for (;;) {
		uint32_t ticks, idle = 1000;

		lseek(fd, 0L, SEEK_SET);
		for (i = 0; i < count; i++)
			if (read(fd, &buf[i], size) != size)
				memset(&buf[i], 0, sizeof(buf[i]));
		time0 = now();
		_uname(&uts.i, sizeof(uts));
		ticks = (time0 - last) * (uts.i.ticks / 10);
		if (!ticks)
			ticks = 1;
		last = time0;

		for (n = i = 0; i < count; i++) {
			struct p_tab *p = &buf[i].p_tab;
			uint32_t d;

			if (p->p_status == P_EMPTY) {
				old[i].pid = 0;
				continue;
			}
			used[i] = p->p_utime + p->p_stime;
			d = used[i];
			if (old[i].pid == p->p_pid)
				d -= old[i].used;
			old[i].pid = p->p_pid;
			old[i].used = used[i];
			d = d * 1000 / ticks;
			cpu[i] = d > 1000 ? 1000 : d;
			idle = idle > cpu[i] ? idle - cpu[i] : 0;
			/* insertion sort */
			for (j = n++; j && cpu[order[j - 1]] < cpu[i]; j--)
				order[j] = order[j - 1];
			order[j] = i;
		}

		if (!once)
			fputs("\033[H", stdout);
		time0 /= 10;
		printf("up %d:%02d:%02d  %d processes\033[K\n",
		       (int)(time0 / 3600), (int)(time0 / 60 % 60),
		       (int)(time0 % 60), n);
		printf("cpu  %3d%% busy\033[K\n", (int)((1000 - idle) / 10));
		printf("mem  %dK of %dK used\033[K\n", uts.i.usedk, uts.i.memk);
		printf("swap %dK of %dK used\033[K\n\033[K\n", uts.i.swapusedk,
		       uts.i.swapk);
		printf("  PID TTY S   KB  CPU%%   TIME CMD\033[K\n");
		for (j = 0; j < n && j < rows - 7; j++) {
			struct p_tab *p = &buf[order[j]].p_tab;
			uint32_t s = used[order[j]] / uts.i.ticks;

			printf("%5d %3d %c %4d %3d.%d %3d:%02d %.8s\033[K\n",
			       p->p_pid, p->p_tty,
			       p->p_status < sizeof(states) - 1 ?
					states[p->p_status] : '?',
			       (int)p->p_size, cpu[order[j]] / 10,
			       cpu[order[j]] % 10, (int)(s / 60), (int)(s % 60),
			       p->p_name);
		}
		if (once)
			return 0;
		fputs("\033[Jq to quit", stdout);
		fflush(stdout);
		if (read(0, &c, 1) == 1 && (c == 'q' || c == 'Q' || c == 3)) {
			putchar('\n');
			return 0;
		}
	}
}
