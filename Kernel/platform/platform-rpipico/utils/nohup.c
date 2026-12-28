/* vi: set sw=4 ts=4: */
/*
 * nohup - invoke a utility immune to hangups.
 *
 * Busybox version based on nohup specification at
 * http://www.opengroup.org/onlinepubs/007904975/utilities/nohup.html
 *
 * Copyright 2006 Rob Landley <rob@landley.net>
 * Copyright 2006 Bernhard Reutner-Fischer
 *
 * Licensed under GPLv2 or later, see file LICENSE in this source tree.
 */
/* From BusyBox 1.36.1. Changed for FUZIX: what it needs of BusyBox is here, with the
 * exits as POSIX has them: 127 no such program, 126 can not be started */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

static void die(const char *name, int how)
{
	fprintf(stderr, "nohup: %s: %s\n", name, strerror(errno));
	exit(how);
}

/* As the lowest free number: the one that was just closed */
static void xopen(const char *name, int flags)
{
	if (open(name, flags, S_IRUSR|S_IWUSR) < 0)
		die(name, 127);
}

/* Compat info: nohup (GNU coreutils 6.8) does this:
# nohup true
nohup: ignoring input and appending output to 'nohup.out'
# nohup true 1>/dev/null
nohup: ignoring input and redirecting stderr to stdout
# nohup true 2>zz
# cat zz
nohup: ignoring input and appending output to 'nohup.out'
# nohup true 2>zz 1>/dev/null
# cat zz
nohup: ignoring input
# nohup true </dev/null 1>/dev/null
nohup: redirecting stderr to stdout
# nohup true </dev/null 2>zz 1>/dev/null
# cat zz
  (nothing)
#
*/

int main(int argc, char **argv)
{
	const char *nohupout;
	char *home;

	if (!argv[1]) {
		fputs("usage: nohup command [arguments]\n", stderr);
		return 127;
	}

	/* If stdin is a tty, detach from it. */
	if (isatty(STDIN_FILENO)) {
		/* bb_error_msg("ignoring input"); */
		close(STDIN_FILENO);
		xopen("/dev/null", O_RDONLY); /* will be fd 0 (STDIN_FILENO) */
	}

	nohupout = "nohup.out";
	/* Redirect stdout to nohup.out, either in "." or in "$HOME". */
	if (isatty(STDOUT_FILENO)) {
		close(STDOUT_FILENO);
		if (open(nohupout, O_CREAT|O_WRONLY|O_APPEND, S_IRUSR|S_IWUSR) < 0) {
			home = getenv("HOME");
			if (home) {
				char *p = malloc(strlen(home) + 11);

				if (!p)
					die("memory", 127);
				strcpy(p, home);
				strcat(p, "/nohup.out");
				nohupout = p;
				xopen(nohupout, O_CREAT|O_WRONLY|O_APPEND);
			} else {
				nohupout = "/dev/null";
				xopen(nohupout, O_WRONLY); /* will be fd 1 */
			}
		}
		fprintf(stderr, "nohup: appending output to %s\n", nohupout);
	}

	/* If we have a tty on stderr, redirect to stdout. */
	if (isatty(STDERR_FILENO)) {
		/* if (stdout_wasnt_a_tty)
			bb_error_msg("redirecting stderr to stdout"); */
		dup2(STDOUT_FILENO, STDERR_FILENO);
	}

	signal(SIGHUP, SIG_IGN);

	argv++;
	execvp(argv[0], argv);
	die(argv[0], errno == ENOENT ? 127 : 126);
	return 127;
}
