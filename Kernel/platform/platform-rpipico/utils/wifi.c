/* wifi: join the network named on the card, show it, set the clock */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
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

static int on(void)
{
	uint32_t last = WIFI_OFF;
	int i;

	if (ioctl(fd, PICOIOC_WIFI_START, 0) == -1) {
		if (errno == ENOENT)
			fputs("wifi: no config_ftp.conf on the card\n", stderr);
		else if (errno == EINVAL)
			fputs("wifi: config_ftp.conf needs ssid= and password=\n", stderr);
		else if (errno == EBUSY)
			fputs("wifi: already on\n", stderr);
		else if (errno == ENODEV)
			fputs("wifi: not in this kernel\n", stderr);
		else
			perror("wifi");
		return 1;
	}
	for (i = 0; i < 80; i++) {
		get();
		if (s.state != last && s.state < WIFI_UP)
			printf("%s...\n", name());
		last = s.state;
		if (s.state >= WIFI_UP)
			break;
		usleep(500000L);
	}
	show();
	return s.state == WIFI_UP ? set_clock() : 1;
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
		return on();
	if (argc == 2 && !strcmp(argv[1], "time"))
		return set_clock();
	fputs("usage: wifi [on|time]\n", stderr);
	return 1;
}
