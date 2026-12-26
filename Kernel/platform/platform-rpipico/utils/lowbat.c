/* lowbat: watch the battery. A low beep first, then messages on both screens, and
   at the end a clean shutdown. Started by /etc/rc, runs all the time: small */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

#define PAUSE	60		/* seconds from one look to the next */
#define AGAIN	10		/* looks from one beep to the next */
#define SURE	3		/* low readings in a row before switching off */
#define GRACE	60		/* seconds from the last warning until then */

static int beep_at = 20, warn_at = 10, off_at = 5;

/* % left, or -1: charging, or not known */
static int level(void)
{
	int fd = open("/dev/tty1", O_RDWR | O_NOCTTY), r = -1, i;

	if (fd == -1)
		return -1;
	if (ioctl(fd, PICOIOC_BATTERY, BATTERY_ASK) != -1)
		for (i = 0; i < 20; i++) {
			usleep(100000L);
			r = ioctl(fd, PICOIOC_BATTERY, BATTERY_GET);
			if (r != -1 || errno != EAGAIN)
				break;
		}
	close(fd);
	/* With the bit for charging it is above 100 too */
	return r > 0 && r <= 100 ? r : -1;
}

static void beep(void)
{
	int fd = open("/dev/tty1", O_RDWR | O_NOCTTY);

	if (fd != -1) {
		ioctl(fd, PICOIOC_BEEP, BEEP_LOW);
		close(fd);
	}
}

static void tell(const char *a, int n, const char *b)
{
	static char tty[] = "/dev/tty1";
	char line[100], num[4], *p = num + 3;
	int fd;

	*p = 0;
	do
		*--p = '0' + n % 10;
	while (n /= 10);
	strcpy(line, "\r\n*** ");
	strcat(line, a);
	strcat(line, p);
	strcat(line, b);
	/* The log is on the card too, and says later why it went off */
	fd = open("/dev/klog", O_WRONLY);
	if (fd != -1) {
		write(fd, line + 6, strlen(line + 6));
		write(fd, "\n", 1);
		close(fd);
	}
	strcat(line, " ***\r\n");
	for (tty[8] = '1'; tty[8] <= '2'; tty[8]++) {
		/* A screen that was stopped with Ctrl+S must not stop us */
		fd = open(tty, O_WRONLY | O_NOCTTY | O_NDELAY);
		if (fd != -1) {
			write(fd, line, strlen(line));
			close(fd);
		}
	}
}

static void switch_off(int r0)
{
	int i, r;

	tell("BATTERY: ", r0, "%. Off in a minute without the charger");
	for (i = 0; i < GRACE; i += 5) {
		if (i % 20 == 0)
			beep();
		sync();
		sleep(5);
		r = level();
		if (r == -1 || r > off_at + 2) {	/* not just noise */
			tell("Not switching off: more than ", off_at, "% again, or charging");
			return;
		}
	}
	execl("/bin/off", "off", NULL);
}

static void watch(void)
{
	int warned = 101, looks = 0, low = 0, r, top = beep_at;

	if (warn_at > top)
		top = warn_at;
	if (off_at > top)
		top = off_at;

	for (;;) {
		r = level();
		if (r == -1 || r > top) {
			/* It goes up and down a little on its own */
			if (r == -1 || r > top + 3) {
				warned = 101;
				looks = 0;
			}
			low = 0;
			sleep(PAUSE);
			continue;
		}
		if (r <= beep_at && looks-- == 0) {
			beep();
			looks = AGAIN - 1;
		}
		if (r <= warn_at && r < warned) {
			warned = r;
			tell("Battery low: ", r, "% left, please charge");
			sync();
		}
		if (r > off_at)
			low = 0;
		else if (++low == SURE) {
			low = 0;
			switch_off(r);
		}
		sleep(low ? PAUSE / 3 : PAUSE);
	}
}

static int percent(const char *s)
{
	int n = atoi(s);

	if (*s < '0' || *s > '9' || n > 90) {
		static const char use[] = "usage: lowbat [beep [message [off]]], in %, 0 for never\n";
		write(2, use, sizeof(use) - 1);
		exit(1);
	}
	return n;
}

int main(int argc, char *argv[])
{
	if (argc > 1)
		beep_at = percent(argv[1]);
	if (argc > 2)
		warn_at = percent(argv[2]);
	if (argc > 3)
		off_at = percent(argv[3]);
	watch();
	return 0;
}
