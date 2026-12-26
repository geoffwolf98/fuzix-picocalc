/* lowbat with a battery and a clock of our own */
#include <stdio.h>
#include <setjmp.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
static int now, beeps, off, reading = -1, last_beep; static char text[20000]; static jmp_buf done;
static int stop; static int (*battery)(int t);
static char logged[5000];
int t_open(const char *n, int f) { return !strcmp(n, "/dev/klog") ? 5 : n[8] - '0' + 10; }
int t_close(int fd) { return 0; }
int t_ioctl(int fd, int what, int arg);
long t_write(int fd, const void *p, unsigned long n) { if (fd == 5) { strncat(logged, p, n); return n; } if (fd > 10) { char b[32]; sprintf(b, "%d@%d", fd - 10, now); strcat(text, b); } strncat(text, p, n); return n; }
unsigned t_sleep(unsigned s) { now += s; if (now > stop) longjmp(done, 1); return 0; }
int t_usleep(long s) { return 0; }
void t_sync(void) {}
int t_execl(const char *p, ...) { off = now; longjmp(done, 2); }
#define open(n, f) t_open(n, f)
#define close t_close
#define ioctl t_ioctl
#define write t_write
#define sleep t_sleep
#define usleep t_usleep
#define sync t_sync
#define execl t_execl
#define main lowbat_main
#include "../../utils/lowbat.c"
#undef main
int t_ioctl(int fd, int what, int arg) {
	if (what == PICOIOC_BEEP) { if (arg == BEEP_LOW) beeps++, last_beep = now; return 0; }
	if (arg == BATTERY_ASK) { reading = battery(now); return 0; }
	return reading; }
static int bad;
#define OK(c) do { if (!(c)) { bad++; printf("FAIL  line %d: %s (beeps %d off %d)\n%s\n", __LINE__, #c, beeps, off, text); } } while (0)
static int lines(void) { int n = 0; char *p = text; while ((p = strstr(p, "***\r\n"))) n++, p++; return n; }
static void run(int (*b)(int), int seconds) { now = beeps = off = 0; text[0] = logged[0] = 0; battery = b; stop = seconds;
	if (!setjmp(done)) watch(); }
/* one percent less every 5 minutes, and noise of one up and down */
static int full(int t) { return 80; }
static int unknown(int t) { return 0; }
static int charging(int t) { return 3 | BATTERY_CHARGING; }
static int drain(int t) { int r = 30 - t / 300; return r < 1 ? 1 : r; }
static int noisy(int t) { return drain(t) + (t / 60 % 3 == 0); }
static int at20(int t) { return 20; }
static int saved(int t) { return t > 700 ? 4 | BATTERY_CHARGING : 4; }
static int saved2(int t) { return t > 70 ? 4 | BATTERY_CHARGING : 4; }
static int blip(int t) { return t > 600 && t < 625 ? 3 : 15; }
int main(void) {
	run(full, 99999); OK(!beeps && !text[0]);
	run(unknown, 99999); OK(!beeps && !text[0]);
	run(charging, 99999); OK(!beeps && !text[0]);
	run(at20, 3599); OK(beeps == 6 && !text[0]);		/* each ten minutes */
	run(drain, 2999); OK(!beeps && !text[0]);		/* 21% */
	run(drain, 5999); OK(beeps == 5 && !text[0]);		/* 11% */
	run(drain, 6299); OK(lines() == 2 && strstr(text, "1@60") && strstr(text, "2@60") && strstr(text, "Battery low: 10% left"));
	run(drain, 99999); OK(off > 7500 && off < 7800 && lines() == 14 && strstr(text, "BATTERY: 5%. Off in a minute"));
	OK(!strncmp(logged, "Battery low: 10% left, please charge\nBattery low: 9% left", 57) && strstr(logged, "\nBATTERY: 5%. Off in a minute without the charger\n") && !strchr(logged, '*') && !strchr(logged, '\r'));
	run(noisy, 99999); OK(off > 7500 && off < 8200 && lines() <= 14);
	run(saved2, 99999); OK(!off && strstr(text, "Not switching off"));
	run(blip, 5000); OK(!off);				/* one low reading is not enough */
	run(saved, 99999); OK(off && off < 300);		/* the charger came too late */
	off_at = 0; run(drain, 99999); OK(!off && beeps > 5 && lines() == 20);
	warn_at = 0; run(drain, 99999); OK(!off && !text[0] && beeps > 5);
	beep_at = 0; run(drain, 99999); OK(!off && !text[0] && !beeps);
	warn_at = 10; run(drain, 99999); OK(!beeps && lines() == 20);
	printf("lowbat: %d bad\n", bad); return bad != 0; }
