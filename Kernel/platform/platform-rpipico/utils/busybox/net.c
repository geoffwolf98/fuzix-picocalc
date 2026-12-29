/* What nc needs of the network, for FUZIX */
#include "libbb.h"
#include <netinet/in.h>
#include <arpa/inet.h>
#ifdef ON_PC
#include <netdb.h>
#include <sys/select.h>
#else
#include "../../pico_ioctl.h"
#include "../../../../../Applications/netd/netdb.h"
#endif

/* Until one of them can be read. There is no poll() here: /dev/sys waits */
int safe_poll(struct pollfd *f, unsigned n, int wait)
{
	unsigned i;
	int ready = 0;
#ifdef ON_PC
	fd_set in;

	FD_ZERO(&in);
	for (i = 0; i < n; i++)
		if (f[i].fd >= 0)
			FD_SET(f[i].fd, &in);
	ready = select(FD_SETSIZE, &in, NULL, NULL, NULL);
	for (i = 0; i < n; i++)
		f[i].revents = f[i].fd >= 0 && FD_ISSET(f[i].fd, &in);
#else
	static int sys = -1;
	struct wait_for w;

	if (sys < 0) {
		sys = open("/dev/sys", O_RDONLY);
		if (sys < 0)
			return -1;
	}
	do {
		w.in = w.out = 0;
		w.wait = wait;
		for (i = 0; i < n; i++)
			if (f[i].fd >= 0)
				w.in |= 1 << f[i].fd;
		ready = ioctl(sys, PICOIOC_WAIT, &w);
	} while (ready < 0 && errno == EINTR);
	for (i = 0; i < n; i++)
		f[i].revents = ready > 0 && f[i].fd >= 0 && w.in >> f[i].fd & 1;
#endif
	return ready;
}

unsigned bb_lookup_port(const char *port, const char *protocol, unsigned standard)
{
	return port ? xstrtou_range(port, 10, 1, 65535) : standard;
}

static void address(struct sockaddr_in *a, const char *name, int port)
{
	struct hostent *h;

	memset(a, 0, sizeof(*a));
	a->sin_family = AF_INET;
	a->sin_port = htons(port);
	if (name) {
		errno = 0;
		h = gethostbyname(name);
		if (h == NULL && errno == ENETDOWN)
			bb_error_msg_and_die("no network, see wifi");
		if (h == NULL || !h->h_addr_list[0])
			bb_error_msg_and_die("can't find the address of '%s'", name);
		memcpy(&a->sin_addr, h->h_addr_list[0], 4);
	}
}

static int new_socket(void)
{
	int s = socket(AF_INET, SOCK_STREAM, 0);

	if (s < 0 && errno == ENETDOWN)
		bb_error_msg_and_die("no network, see wifi");
	if (s < 0)
		bb_perror_msg_and_die("socket");
	return s;
}

int create_and_connect_stream_or_die(const char *peer, int port)
{
	struct sockaddr_in a;
	int s;

	address(&a, peer, port);
	s = new_socket();
	if (connect(s, (struct sockaddr *)&a, sizeof(a)))
		bb_perror_msg_and_die("can't connect to %s", peer);
	return s;
}

int create_and_bind_stream_or_die(const char *name, int port)
{
	struct sockaddr_in a;
	int s;

	if (port == 0)
		bb_error_msg_and_die("-l needs -p port");
	address(&a, name, port);
	s = new_socket();
#ifdef ON_PC
	{
		int one = 1;

		setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	}
#endif
	if (bind(s, (struct sockaddr *)&a, sizeof(a)))
		bb_perror_msg_and_die("bind");
	return s;
}

void xlisten(int fd, int n)
{
	if (listen(fd, n))
		bb_perror_msg_and_die("listen");
}
