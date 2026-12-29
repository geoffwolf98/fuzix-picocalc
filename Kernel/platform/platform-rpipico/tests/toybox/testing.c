/*
 * testing: runs one test of Toybox, for the scripts that convert.py makes.
 *
 * testing [-w] [-c command] name command result infile stdin
 * testing -s command        if it fails, leave out the next test
 * testing -r dir script...  run scripts, as user 100 and in a directory of their own
 *
 * The results go to dir/log.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define ROOM 8192
#define SECONDS 15

static char want[ROOM], got[ROOM + 1];
static int child, late;

/* As echo -ne. Gives the length */
static int plain(const char *s, char *to)
{
	static const char from[] = "ntrabfve\\", into[] = "\n\t\r\a\b\f\v\033\\";
	const char *p;
	int n = 0, i, v;

	while (*s && n < ROOM) {
		if (*s != '\\' || !s[1]) {
			to[n++] = *s++;
			continue;
		}
		s++;
		if ((p = strchr(from, *s)) != NULL) {
			to[n++] = into[p - from];
			s++;
		} else if (*s == '0') {
			for (s++, v = i = 0; i < 3 && *s >= '0' && *s <= '7'; i++)
				v = v * 8 + *s++ - '0';
			to[n++] = v;
		} else if (*s == 'x') {
			for (s++, v = i = 0; i < 2 && *s && strchr("0123456789abcdefABCDEF", *s); i++, s++)
				v = v * 16 + (*s <= '9' ? *s - '0' : (*s & 15) + 9);
			to[n++] = v;
		} else if (*s == 'c')
			break;
		else
			to[n++] = '\\';
	}
	return n;
}

static void put(const char *name, const char *s)
{
	int n = plain(s, got), fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);

	if (fd == -1 || write(fd, got, n) != n)
		perror(name);
	close(fd);
}

static void show(FILE *f, const char *what, const char *s, int n)
{
	int i;

	fprintf(f, "   %s ", what);
	for (i = 0; i < n && i < 400; i++)
		if (s[i] == '\n')
			fputs("\\n", f);
		else if (s[i] == '\t')
			fputs("\\t", f);
		else if (s[i] < 32 || s[i] > 126)
			fprintf(f, "\\x%02x", s[i] & 255);
		else
			putc(s[i], f);
	fputs(i < n ? "...\n" : "\n", f);
}

/* Spaces and tabs are all one space, and none at the end of a line */
static int squeeze(char *s, int n)
{
	int i, k = 0;

	for (i = 0; i < n; i++) {
		if (s[i] == ' ' || s[i] == '\t') {
			if (k && s[k - 1] != ' ' && s[k - 1] != '\n')
				s[k++] = ' ';
		} else {
			if (s[i] == '\n' && k && s[k - 1] == ' ')
				k--;
			s[k++] = s[i];
		}
	}
	return k;
}

static void ring(int sig)
{
	late = 1;
	kill(-child, SIGKILL);
}

/* The status, or -1. What it writes is in out */
static int run(const char *cmd, const char *in, const char *out)
{
	int st, pid, fd;

	child = fork();
	if (child == 0) {
		setpgrp();
		fd = open(in, O_RDONLY);
		dup2(fd, 0);
		close(fd);
		if (out) {
			fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0666);
			dup2(fd, 1);
			close(fd);
			fd = open("../errors", O_WRONLY | O_CREAT | O_TRUNC, 0666);
			dup2(fd, 2);
			close(fd);
		}
		execl("/bin/sh", "sh", "-c", cmd, NULL);
		_exit(127);
	}
	if (child == -1)
		return -1;
	late = 0;
	signal(SIGALRM, ring);
	alarm(SECONDS);
	while ((pid = wait(&st)) != child)
		if (pid == -1 && errno != EINTR)
			return -1;
	alarm(0);
	kill(-child, SIGKILL);
	return st;
}

static int all(const char *dir, char **script)
{
	char path[256], line[256];
	int st, ok, bad, skip, oks = 0, bads = 0, skips = 0;
	FILE *f;

	umask(022);
	if (chdir("/") || mkdir(dir, 0755) || chdir(dir) || mkdir("w", 0755)) {
		perror(dir);
		return 2;
	}
	chown(".", 100, 100);
	chown("w", 100, 100);
	if (geteuid() == 0 && (setgid(100) || setuid(100))) {
		perror("user 100");
		return 2;
	}
	for (; *script; script++) {
		if ((f = fopen("log", "a")) != NULL) {
			fprintf(f, "== %s\n", *script);
			fclose(f);
		}
		unlink("skip");
		unlink("count");
		child = fork();
		if (child == 0) {
			if (chdir("w"))
				_exit(1);
			close(0);
			open("/dev/null", O_RDONLY);
			dup2(open("../noise", O_WRONLY | O_CREAT | O_TRUNC, 0666), 1);
			dup2(1, 2);
			execl("/bin/sh", "sh", *script, NULL);
			_exit(127);
		}
		while (wait(&st) != child);
		ok = bad = skip = 0;
		if ((f = fopen("count", "r")) != NULL) {
			while (fgets(line, sizeof(line), f))
				if (*line == 'o') ok++;
				else if (*line == 'F') bad++;
				else skip++;
			fclose(f);
		}
		printf("%-10s %3d ok %3d failed %3d left out%s\n", strrchr(*script, '/') ? strrchr(*script, '/') + 1 : *script,
			ok, bad, skip, st ? ", the script failed" : "");
		fflush(stdout);
		oks += ok; bads += bad; skips += skip;
		/* Only its own directory, by a name that is made here */
		sprintf(path, "chmod -R 700 w; rm -rf w; mkdir w");
		run(path, "/dev/null", "/dev/null");
	}
	printf("%d ok, %d failed, %d left out\n", oks, bads, skips);
	return 0;
}

static void count(char c)
{
	int fd = open("../count", O_WRONLY | O_CREAT | O_APPEND, 0666);
	char s[2];

	s[0] = c;
	s[1] = '\n';
	write(fd, s, 2);
	close(fd);
}

int main(int argc, char *argv[])
{
	int c, st, n, m, fd, blanks = 0;
	char *cmd = NULL, *line;
	const char *name;
	FILE *f;

	while ((c = getopt(argc, argv, "wc:s:r:")) != -1)
		switch (c) {
		case 'w': blanks = 1; break;
		case 'c': cmd = optarg; break;
		case 's':
			if (run(optarg, "/dev/null", "/dev/null"))
				close(open("../skip", O_WRONLY | O_CREAT, 0666));
			return 0;
		case 'r': return all(optarg, argv + optind);
		default: return 2;
		}
	argv += optind;
	if (argc - optind != 5 || access("../log", W_OK)) {
		fputs("testing: it is for the scripts of convert.py\n", stderr);
		return 2;
	}
	if (unlink("../skip") == 0) {
		count('s');
		return 0;
	}
	line = argv[1];
	if (cmd) {
		line = malloc(strlen(cmd) + strlen(argv[1]) + 2);
		sprintf(line, "%s %s", cmd, argv[1]);
	}
	name = *argv[0] ? argv[0] : line;
	if (*argv[3])
		put("input", argv[3]);
	else
		unlink("input");
	put("../stdin", argv[4]);
	/* What goes to the errors is not looked at, but good to see */
	st = run(line, "../stdin", "../actual");
	n = plain(argv[2], want);
	fd = open("../actual", O_RDONLY);
	m = fd == -1 ? 0 : read(fd, got, ROOM);
	close(fd);
	if (blanks) {
		n = squeeze(want, n);
		m = squeeze(got, m);
	}
	if (!late && n == m && !memcmp(want, got, n) && !(WIFEXITED(st) && WEXITSTATUS(st) > 128))
		count('o');
	else {
		count('F');
		if ((f = fopen("../log", "a")) != NULL) {
			fprintf(f, "FAIL %s: %s\n", name, line);
			if (*argv[3])
				show(f, "infile", argv[3], strlen(argv[3]));
			if (*argv[4])
				show(f, "stdin ", argv[4], strlen(argv[4]));
			show(f, "wanted", want, n);
			show(f, "got   ", got, m);
			if ((fd = open("../errors", O_RDONLY)) != -1) {
				m = read(fd, got, 200);
				if (m > 0)
					show(f, "errors", got, m);
				close(fd);
			}
			if (late)
				fprintf(f, "   stopped after %d seconds\n", SECONDS);
			else if (st > 255 && WEXITSTATUS(st) > 128)
				fprintf(f, "   ended by signal %d\n", WEXITSTATUS(st) - 128);
			fclose(f);
		}
	}
	unlink("input");
	return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}
