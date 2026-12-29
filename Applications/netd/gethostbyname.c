/*
 * gethostbyname: asks the name servers in /etc/resolv.conf (at most two) for the
 * IPv4 addresses of a name. No packed structures: each field is taken from its
 * bytes, as the order and alignment of the processor differ.
 */

#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include "netdb.h"

#define MAXADDRS 4	/* addresses kept */
#define MAXNS 2		/* name servers asked */
#ifndef RESOLV_CONF
#define RESOLV_CONF "/etc/resolv.conf"
#endif
#ifndef DNS_PORT
#define DNS_PORT 53
#endif

int h_errno;

static uint8_t buf[512];
static uint8_t addrs[MAXADDRS][4];
static char *list[MAXADDRS + 1];
static struct hostent host = { NULL, NULL, AF_INET, 4, list };

/* It is only good for one signal: without another, the second name server that does
 * not answer in time ended the program */
static void alarm_handler(int signum)
{
	signal(SIGALRM, alarm_handler);
}

static unsigned int get16(const uint8_t *p)
{
	return p[0] << 8 | p[1];
}

/* Returns the length of the question, 0 if the name is no good */
static int question(const char *name, unsigned int id)
{
	uint8_t *o = buf + 12, *len = o++;

	if (!*name || strlen(name) > 253)
		return 0;
	memset(buf, 0, 12);
	buf[0] = id >> 8;
	buf[1] = id;
	buf[2] = 1;		/* let the server ask others */
	buf[5] = 1;		/* one question */
	for (;; name++) {
		if (*name && *name != '.') {
			*o++ = *name;
			continue;
		}
		*len = o - len - 1;
		if (!*len || *len > 63)
			return 0;
		len = o++;
		if (!*name || !name[1])
			break;
	}
	*len = 0;
	*o++ = 0;
	*o++ = 1;		/* an address */
	*o++ = 0;
	*o++ = 1;		/* of the internet */
	return o - buf;
}

static const uint8_t *skip_name(const uint8_t *p, const uint8_t *end)
{
	while (p < end) {
		if (*p == 0)
			return p + 1;
		if (*p >= 0xC0)
			return p + 2;
		p += *p + 1;
	}
	return end;
}

/* 1: found. 0: there is no such name. -1: not the answer, or not a good one */
static int answer(int n, unsigned int id)
{
	const uint8_t *p = buf + 12, *end = buf + n;
	unsigned int i, len;
	int found = 0;

	if (n < 12 || get16(buf) != id || !(buf[2] & 0x80))
		return -1;
	if ((buf[3] & 15) == 3)
		return 0;
	if (buf[3] & 15)
		return -1;
	for (i = get16(buf + 4); i && p < end; i--)
		p = skip_name(p, end) + 4;
	for (i = get16(buf + 6); i && found < MAXADDRS; i--) {
		p = skip_name(p, end);
		if (end - p < 10)
			break;
		len = get16(p + 8);
		if (end - p < 10 + (int)len)
			break;
		/* There may be other names for it in between */
		if (get16(p) == 1 && get16(p + 2) == 1 && len == 4) {
			memcpy(addrs[found], p + 10, 4);
			list[found] = (char *)addrs[found];
			found++;
		}
		p += 10 + len;
	}
	list[found] = NULL;
	return found != 0;
}

static int servers(struct in_addr *ns)
{
	int fd = open(RESOLV_CONF, O_RDONLY), n, found = 0;
	char *line, *p;

	if (fd < 0)
		return 0;
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 1)
		return 0;
	buf[n] = 0;
	for (line = strtok((char *)buf, "\r\n"); line && found < MAXNS; line = strtok(NULL, "\r\n")) {
		if (strncmp(line, "nameserver", 10))
			continue;
		p = line + 10;
		while (*p == ' ' || *p == '\t')
			p++;
		if (inet_pton(AF_INET, p, &ns[found]) == 1)
			found++;
	}
	return found;
}

struct hostent *gethostbyname(char *name)
{
	static unsigned int id;
	struct in_addr ns[MAXNS];
	struct sockaddr_in to;
	void (*old)(int);
	int count, try, fd, n, r = -1;

	host.h_name = name;
	if (inet_pton(AF_INET, name, addrs[0]) == 1) {
		list[0] = (char *)addrs[0];
		list[1] = NULL;
		return &host;
	}
	h_errno = TRY_AGAIN;
	count = servers(ns);
	if (!count) {
		h_errno = NO_RECOVERY;
		/* Leaves ENETDOWN in errno if that is why */
		fd = socket(AF_INET, SOCK_DGRAM, 0);
		if (fd >= 0)
			close(fd);
		return NULL;
	}
	if (!id)
		id = time(NULL) * 31 + getpid();
	old = signal(SIGALRM, alarm_handler);
	for (try = 0; try < 6 && r < 0; try++) {
		id = (id + 1) & 0xFFFF;
		fd = socket(AF_INET, SOCK_DGRAM, 0);
		if (fd < 0)
			break;
		memset(&to, 0, sizeof(to));
		to.sin_family = AF_INET;
		to.sin_port = htons(DNS_PORT);
		to.sin_addr = ns[try % count];
		n = question(name, id);
		if (!n) {
			close(fd);
			r = 0;
			break;
		}
		if (connect(fd, (struct sockaddr *)&to, sizeof(to)) == 0 && write(fd, buf, n) == n) {
			alarm(2);
			while (r < 0 && (n = read(fd, buf, sizeof(buf))) > 0)
				r = answer(n, id);
			alarm(0);
		}
		close(fd);
	}
	signal(SIGALRM, old);
	if (r == 1)
		return &host;
	if (r == 0)
		h_errno = HOST_NOT_FOUND;
	return NULL;
}
