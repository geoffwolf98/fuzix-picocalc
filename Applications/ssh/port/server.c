/* What only the server needs */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pwd.h>
#include <time.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <termios.h>
#include "port.h"

/* /dev/pty0 is the other end of /dev/tty8, /dev/pty3 of /dev/tty11 (devpty.h) */
#define PTYS 4
#define FIRST 8

int fuzix_pty(int *master, int *slave, char *name, int size)
{
	char pty[12];
	int i;

	for (i = 0; i < PTYS; i++) {
		snprintf(pty, sizeof(pty), "/dev/pty%d", i);
		snprintf(name, size, "/dev/tty%d", FIRST + i);
		/* An older image does not have them */
		if (access(pty, 0))
			mknod(pty, S_IFCHR | 0600, 8 << 8 | i);
		if (access(name, 0))
			mknod(name, S_IFCHR | 0660, 2 << 8 | (FIRST + i));
		*master = open(pty, O_RDWR | O_NOCTTY);
		if (*master < 0)
			continue;
		*slave = open(name, O_RDWR | O_NOCTTY);
		if (*slave >= 0) {
			fcntl(*master, F_SETFD, FD_CLOEXEC);
			return 1;
		}
		close(*master);
	}
	return 0;
}

/* The accounts of /etc/passwd. Many have no password there, root too at first. That is
   good enough at the keyboard but not here: Dropbear refuses an empty one. What crypt()
   can not have made is no password either. */
struct passwd *fuzix_account(const char *name)
{
	struct passwd *pw = getpwnam(name);

	if (pw && strlen(pw->pw_passwd) != 13)
		pw->pw_passwd = "";
	return pw;
}

/* Only for a user's own files, and that user is root: no change needed. Others
   can not have keys. */
int seteuid(uid_t u)
{
	if (u == geteuid())
		return 0;
	errno = EPERM;
	return -1;
}

int setegid(gid_t g)
{
	if (g == getegid())
		return 0;
	errno = EPERM;
	return -1;
}

int sigemptyset(sigset_t *s)
{
	*s = 0;
	return 0;
}

size_t strftime(char *s, size_t n, const char *f, const struct tm *t)
{
	return 0;	/* the log goes without a date */
}

struct hostent *gethostbyaddr(const char *a, int n, int t)
{
	return NULL;
}

#undef initgroups
extern int initgroups(const char *, gid_t);
int fuzix_initgroups(const char *name, gid_t gid)
{
	return initgroups(name, gid) < 0 && errno != ENOSYS ? -1 : 0;
}

/* There is no syslog. Not on the screen of who works there: in a file, new at each start */
void fuzix_log(void)
{
	int fd;

	unlink("/var/sshd.log");
	fd = open("/var/sshd.log", O_WRONLY | O_CREAT | O_EXCL | O_APPEND, 0600);
	if (fd < 0)
		fd = open("/dev/null", O_RDWR);
	if (fd > 2) {
		dup2(fd, 2);
		close(fd);
	}
	fd = open("/dev/null", O_RDWR);
	if (fd > 2) {
		dup2(fd, 0);
		dup2(fd, 1);
		close(fd);
	}
}
