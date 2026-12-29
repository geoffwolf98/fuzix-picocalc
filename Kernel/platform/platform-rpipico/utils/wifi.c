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

#define MODE "/etc/wifi.mode"
#define SERVERS "/etc/rc.wifi"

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

/* What happens at the start. A missing or damaged file is as "enable", or the
   PicoCalc could no longer be reached */
enum { ENABLE, OPTIONAL, DISABLE };
static const char *const modes[] = { "enable", "optional", "disable" };
static const char *const meaning[] = {
	"Wi-Fi goes on at each start",
	"Wi-Fi is off after a start, until \"wifi on\"",
	"no Wi-Fi, its memory is for programs"
};

static int find_mode(const char *p)
{
	int i;

	for (i = ENABLE; i <= DISABLE; i++)
		if (!strcmp(p, modes[i]))
			return i;
	return -1;
}

static int get_mode(void)
{
	char b[16];
	int f = open(MODE, O_RDONLY), n = 0;

	if (f != -1) {
		n = read(f, b, sizeof(b) - 1);
		close(f);
	}
	b[n > 0 ? n : 0] = 0;
	b[strcspn(b, " \t\r\n")] = 0;
	n = find_mode(b);
	return n == -1 ? ENABLE : n;
}

/* The old one stays until the new one is complete */
static int put_mode(int mode)
{
	int n = strlen(modes[mode]), f, bad;

	umask(022);
	f = open(MODE ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (f != -1) {
		bad = write(f, modes[mode], n) != n || write(f, "\n", 1) != 1;
		if (close(f) == 0 && !bad && rename(MODE ".new", MODE) == 0) {
			sync();
			return 0;
		}
	}
	perror("wifi: " MODE);
	return 1;
}

static int give(void)
{
	return ioctl(fd, PICOIOC_WIFI_GIVE, 0);
}

static int set_mode(int mode)
{
	int kb;

	get();
	if (geteuid()) {
		fputs("wifi: only root can change this\n", stderr);
		return 1;
	}
	if (put_mode(mode))
		return 1;
	printf("%s: %s\n", modes[mode], meaning[mode]);
	if (mode != DISABLE) {
		if (s.given)
			puts("The programs have its memory now: restart first.");
		else if (s.state == WIFI_OFF)
			puts("Now it is off. To have it on: wifi on");
		return 0;
	}
	kb = give();
	if (kb != -1)
		printf("Programs have %d KB from now on.\n", kb);
	else if (errno == EBUSY)
		puts("It was on since the last start, so this begins with the next one.");
	else {
		perror("wifi");
		return 1;
	}
	return 0;
}

/* For /etc/rc: 0 if it is to go on */
static int boot(void)
{
	int mode = get_mode(), kb;

	if (mode == DISABLE) {
		get();
		if (!s.given && (kb = give()) != -1)
			printf("Wi-Fi is disabled: %d KB for programs\n", kb);
	}
	return mode != ENABLE;
}

/* sshd and ftpd. Those that run already have their port, and the new ones end */
static void servers(void)
{
	if (access(SERVERS, 0) == 0)
		system("sh " SERVERS " </dev/null >/dev/null 2>&1");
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
	printf("setting: %s (%s)\n", modes[get_mode()], meaning[get_mode()]);
	if (s.given)
		puts("The programs have its memory until the next start");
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
		int e = errno;

		get();
		errno = e;
		if (errno == EBUSY && (wait || s.state != WIFI_UP))
			other = 1;
		else if (errno == ENOMEM && s.given)
			fputs("wifi: disabled, and the programs have its memory.\n"
				"To have it back: wifi enable (or wifi optional), and restart\n", stderr);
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
	if (s.state != WIFI_UP) {
		if (s.state != WIFI_FAILED)
			fputs("It goes on trying. \"wifi on wait\" waits, and starts the servers then\n", stderr);
		return 1;
	}
	if (!other) {
		name_servers();
		set_clock();		/* works without, too */
	}
	servers();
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
	if (argc == 2 && !strcmp(argv[1], "boot"))
		return boot();
	if (argc == 2 && find_mode(argv[1]) != -1)
		return set_mode(find_mode(argv[1]));
	fputs("usage: wifi [on [wait]|enable|optional|disable|time]\n", stderr);
	return 1;
}
