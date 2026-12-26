/* What Dropbear needs and FUZIX does not have */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <termios.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "port.h"
#include "pico_ioctl.h"
#include "tomcrypt.h"

/* FUZIX gives a program 4 kB of stack, above everything else. This is the last
   of what is below it, so the stack can grow into it. port.ld-check in the
   Makefile looks if it really is the last. */
char ssh_more_stack[12288] __attribute__((common, aligned(8)));

static int sys(void)
{
	static int fd = -1;

	if (fd < 0) {
		fd = open("/dev/sys", O_RDONLY);
		/* Out of the way: the first ones are for input and output */
		if (fd >= 0 && fd < 3) {
			int n = fcntl(fd, F_DUPFD, 3);
			close(fd);
			fd = n;
		}
		if (fd >= 0)
			fcntl(fd, F_SETFD, FD_CLOEXEC);
	}
	return fd;
}

int select(int n, fd_set *r, fd_set *w, fd_set *x, struct timeval *t)
{
	struct wait_for f;
	int ready;
	uint16_t all = n >= 16 ? 0xFFFF : (1 << n) - 1;

	f.in = r ? r->bits & all : 0;
	f.out = w ? w->bits & all : 0;
	f.wait = -1;
	if (t)
		f.wait = t->tv_sec > 1000000L ? 1000000000L : t->tv_sec * 1000L + t->tv_usec / 1000;
	ready = ioctl(sys(), PICOIOC_WAIT, &f);
	if (ready < 0)
		return -1;
	if (r)
		r->bits = f.in;
	if (w)
		w->bits = f.out;
	if (x)
		x->bits = 0;
	return ready;
}

/* Only good numbers, or none: then Dropbear stops */
ssize_t getrandom(void *buf, size_t len, unsigned flags)
{
	struct noise n;
	unsigned char *p = buf;
	hash_state h;
	size_t left = len;

	(void)flags;
	while (left) {
		unsigned char sum[32];
		int i;
		size_t part = left < 32 ? left : 32;

		sha256_init(&h);
		for (i = 0; i < 16; i++) {
			if (ioctl(sys(), PICOIOC_NOISE, &n) < 0) {
				errno = ENOSYS;
				return -1;
			}
			sha256_process(&h, (unsigned char *)&n, sizeof(n));
		}
		sha256_done(&h, sum);
		memcpy(p, sum, part);
		p += part;
		left -= part;
		memset(sum, 0, sizeof(sum));
	}
	memset(&n, 0, sizeof(n));
	memset(&h, 0, sizeof(h));
	return len;
}

int getsockopt(int fd, int l, int o, void *v, socklen_t *n)
{
	struct sockaddr_in a;
	socklen_t len = sizeof(a);

	/* SO_ERROR, after a connect() that waited: it worked if there is an other end */
	*(int *)v = getpeername(fd, (struct sockaddr *)&a, &len) ? ECONNREFUSED : 0;
	return 0;
}

int setsockopt(int fd, int l, int o, const void *v, socklen_t n)
{
	return 0;
}

struct servent *getservbyname(const char *name, const char *proto)
{
	static struct servent s;

	if (strcmp(name, "ssh"))
		return NULL;
	s.s_port = htons(22);
	return &s;
}

int sigaction(int sig, const struct sigaction *n, struct sigaction *old)
{
	return signal(sig, n->sa_handler) == SIG_ERR ? -1 : 0;
}

/* The library's opens /dev/tty, and does not say why if it can not */
char *ssh_getpass(char *prompt)
{
	static char pass[128];
	struct termios old, t;
	int fd = 0, n = 0, r, tty;
	char c = 0;

	if (!isatty(0) && (fd = open("/dev/tty", O_RDWR)) < 0) {
		perror("/dev/tty");
		return NULL;
	}
	write(2, prompt, strlen(prompt));
	tty = tcgetattr(fd, &old) == 0;
	if (tty) {
		t = old;
		t.c_lflag &= ~(ECHO | ECHOE | ECHOK);
		tcsetattr(fd, TCSANOW, &t);
	}
	while ((r = read(fd, &c, 1)) == 1 && c != '\n' && c != '\r')
		if (n < (int)sizeof(pass) - 1)
			pass[n++] = c;
	pass[n] = 0;
	if (r < 0)
		perror("\npassword");
	if (tty)
		tcsetattr(fd, TCSANOW, &old);
	write(2, "\n", 1);
	if (fd)
		close(fd);
	return r == 1 ? pass : NULL;
}
