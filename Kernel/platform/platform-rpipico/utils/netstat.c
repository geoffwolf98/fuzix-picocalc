/* netstat: the sockets in use */
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

static const char *const kinds[] = { "tcp", "udp", "icmp" };
static const char *const states[] = {
	"", "", "new", "bound", "listening", "accepting", "waiting", "connecting",
	"connected", "ending", "closing", "closed", "dead"
};

static void show(uint32_t address, uint16_t port)
{
	unsigned char *a = (unsigned char *)&address;
	char s[24];

	if (!address && !port)
		sprintf(s, "-");
	else
		sprintf(s, "%d.%d.%d.%d:%d", a[0], a[1], a[2], a[3], (port & 255) << 8 | port >> 8);
	printf(" %-21s", s);
}

int main(int argc, char *argv[])
{
	struct net_line l;
	int fd = open("/dev/sys", O_RDONLY);

	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	printf("%-4s %-21s %-21s %s\n", "kind", "here", "there", "state");
	l.index = 0;
	while (ioctl(fd, PICOIOC_NET_LINE, &l) == 0) {
		printf("%-4s", l.kind < 3 ? kinds[l.kind] : "?");
		show(l.address, l.port);
		show(l.to_address, l.to_port);
		printf(" %s\n", l.state < sizeof(states) / sizeof(states[0]) ? states[l.state] : "?");
	}
	if (errno != ENOENT) {
		fputs("netstat: not in this kernel\n", stderr);
		return 1;
	}
	return 0;
}
