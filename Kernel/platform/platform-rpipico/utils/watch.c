/* watch: run a command every few seconds, and show what fits on the screen */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/wait.h>

static struct termios saved;
static char cmd[512];
static unsigned char in[512];
static int rows = 24, cols = 80;

static void restore(void)
{
	tcsetattr(0, TCSANOW, &saved);
}

static void stop(int sig)
{
	(void)sig;
	write(1, "\n", 1);
	restore();
	_exit(0);
}

/* The command's output from line y on. Returns the first line not used. */
static int show(int fd, int y)
{
	int x = 0, n, i, esc = 0;

	while (y < rows - 1 && (n = read(fd, in, sizeof(in))) > 0) {
		for (i = 0; i < n && y < rows - 1; i++) {
			int c = in[i];
			if (esc) {
				/* Leave out what would move the cursor */
				if (esc == 1 && c == '[')
					esc = 2;
				else if (esc == 1 || (c >= '@' && c <= '~'))
					esc = 0;
			} else if (c == 27)
				esc = 1;
			else if (c == '\n') {
				fputs(x < cols ? "\033[K\n" : "\n", stdout);
				x = 0;
				y++;
			} else if (c == '\t') {
				do {
					if (x < cols)
						putchar(' ');
				} while (++x % 8);
			} else if (c >= ' ' && c != 127) {
				if (x < cols)
					putchar(c);
				x++;
			}
		}
	}
	if (x) {
		fputs(x < cols ? "\033[K\n" : "\n", stdout);
		y++;
	}
	return y;
}

int main(int argc, char *argv[])
{
	struct termios t;
	struct winsize w;
	int secs = 2, title = 1, i, y, p[2], null;
	pid_t pid;
	char c, *name;

	/* What follows the command is for the command */
	for (i = 1; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "-t"))
			title = 0;
		else if (!strncmp(argv[i], "-n", 2)) {
			const char *v = argv[i][2] ? argv[i] + 2 : ++i < argc ? argv[i] : "";
			secs = atoi(v);
			if (secs < 1 || secs > 3600) {
				fputs("watch: -n is 1 to 3600 seconds\n", stderr);
				return 1;
			}
		} else {
			i = argc;
			break;
		}
	}
	if (i >= argc) {
		fputs("usage: watch [-n seconds] [-t] command [argument...]\n", stderr);
		return 1;
	}
	for (; i < argc; i++) {
		if (strlen(cmd) + strlen(argv[i]) + 2 > sizeof(cmd)) {
			fputs("watch: command too long\n", stderr);
			return 1;
		}
		if (*cmd)
			strcat(cmd, " ");
		strcat(cmd, argv[i]);
	}
	/* As it is in the title */
	name = strdup(cmd);
	if (!name)
		return 1;
	for (i = 0; name[i]; i++)
		if ((unsigned char)name[i] < ' ' || name[i] == 127)
			name[i] = ' ';
	if (tcgetattr(0, &saved)) {
		perror("watch");
		return 1;
	}
	null = open("/dev/null", O_RDONLY);
	atexit(restore);
	signal(SIGINT, stop);
	signal(SIGTERM, stop);
	t = saved;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 10;	/* a second at a time */
	tcsetattr(0, TCSANOW, &t);
	fputs("\033[H\033[J", stdout);

	for (;;) {
		/* The font can change */
		if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > 3 && w.ws_col > 3) {
			rows = w.ws_row;
			cols = w.ws_col;
		}
		fflush(stdout);
		if (pipe(p)) {
			perror("watch");
			return 1;
		}
		pid = fork();
		if (pid == 0) {
			if (null != -1)
				dup2(null, 0);
			dup2(p[1], 1);
			dup2(p[1], 2);
			close(p[0]);
			close(p[1]);
			execl("/bin/sh", "sh", "-c", cmd, NULL);
			_exit(127);
		}
		close(p[1]);
		if (pid == -1) {
			perror("watch");
			return 1;
		}
		y = 0;
		fputs("\033[H", stdout);
		if (title && rows > 4) {
			char s[24];
			int left;
			sprintf(s, "Every %ds: ", secs);
			left = cols - 1 - strlen(s);
			printf("%s%.*s\033[K\n\033[K\n", s, left > 0 ? left : 0, name);
			y = 2;
		}
		show(p[0], y);
		fputs("\033[J", stdout);
		fflush(stdout);
		/* If it had more to say, this ends it */
		close(p[0]);
		waitpid(pid, NULL, 0);
		for (i = 0; i < secs; i++)
			if (read(0, &c, 1) == 1) {
				if (c == 'q' || c == 'Q') {
					putchar('\n');
					return 0;
				}
				break;
			}
	}
}
