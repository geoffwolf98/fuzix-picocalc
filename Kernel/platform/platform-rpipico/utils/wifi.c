/* wifi: join the network named on the card, show it, set the clock */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include "../pico_ioctl.h"

static int fd;
static struct wifi_status s;

static const char *const states[] = {
	"off", "starting", "joining", "waiting for an address", "connected",
	"the Wi-Fi chip does not answer", "network not found",
	"wrong password", "connection lost"
};

static void get(void)
{
	if (ioctl(fd, PICOIOC_WIFI_STATUS, &s) == -1) {
		fputs("wifi: not in this kernel\n", stderr);
		exit(1);
	}
}

static const char *name(void)
{
	return s.state < sizeof(states) / sizeof(states[0]) ? states[s.state] : "?";
}

static void show(void)
{
	unsigned char a[4];

	get();
	printf("wifi: %s\n", name());
	if (s.state == WIFI_UP) {
		memcpy(a, &s.address, 4);
		printf("address %d.%d.%d.%d, signal %ld dBm\n", a[0], a[1], a[2], a[3], (long)s.signal);
	}
	if (s.state != WIFI_OFF)
		printf("stack never used: %lu bytes\n", (unsigned long)s.stack_free);
}

/* For the programs that look up names */
static void name_servers(void)
{
	unsigned char *a;
	FILE *f;
	int i;

	if (!s.names[0])
		return;
	f = fopen("/etc/resolv.conf", "w");
	if (!f)
		return;
	for (i = 0; i < 2; i++)
		if (s.names[i]) {
			a = (unsigned char *)&s.names[i];
			fprintf(f, "nameserver %d.%d.%d.%d\n", a[0], a[1], a[2], a[3]);
		}
	fclose(f);
}

static int set_clock(void)
{
	time_t t;
	int i;

	for (i = 0; i < 60; i++) {
		get();
		if (s.time)
			break;
		usleep(500000L);
	}
	if (!s.time) {
		fputs("wifi: no time from the network\n", stderr);
		return 1;
	}
	t = s.time;
	if (stime(&t) == -1) {
		perror("wifi: clock");
		return 1;
	}
	printf("clock set: %s", ctime(&t));
	return 0;
}

/* wait: until there is a network, however long it takes */
static int on(int wait)
{
	uint32_t last = WIFI_OFF;
	int i, other = 0;

	umask(022);
	if (ioctl(fd, PICOIOC_WIFI_START, 0) == -1) {
		/* Somebody else did it, as at the start, where sshd and ftpd both
		   wait for the network */
		if (errno == EBUSY && wait)
			other = 1;
		else if (errno == ENOENT)
			fputs("wifi: no config_ftp.conf on the card\n", stderr);
		else if (errno == EINVAL)
			fputs("wifi: config_ftp.conf needs ssid= and password=\n", stderr);
		else if (errno == EBUSY)
			fputs("wifi: already on\n", stderr);
		else if (errno == ENODEV)
			fputs("wifi: not in this kernel\n", stderr);
		else
			perror("wifi");
		if (!other)
			return 1;
	}
	for (i = 0; wait || i < 80; i++) {
		get();
		if (s.state != last && s.state != WIFI_UP)
			printf("%s...\n", name());
		last = s.state;
		if (s.state == WIFI_UP || s.state == WIFI_FAILED ||
		    (s.state == WIFI_BAD_PASSWORD && !wait))
			break;
		/* The kernel tries again by itself */
		if (i < 80)
			usleep(500000L);
		else
			sleep(3);
	}
	show();
	if (s.state != WIFI_UP)
		return 1;
	if (other)
		return 0;
	name_servers();
	set_clock();		/* works without, too */
	return 0;
}

int main(int argc, char *argv[])
{
	setbuf(stdout, NULL);
	fd = open("/dev/sys", O_RDONLY);
	if (fd == -1) {
		perror("/dev/sys");
		return 1;
	}
	if (argc == 1) {
		show();
		return 0;
	}
	if (argc == 2 && !strcmp(argv[1], "on"))
		return on(0);
	if (argc == 3 && !strcmp(argv[1], "on") && !strcmp(argv[2], "wait"))
		return on(1);
	if (argc == 2 && !strcmp(argv[1], "time"))
		return set_clock();
	fputs("usage: wifi [on [wait]|time]\n", stderr);
	return 1;
}
