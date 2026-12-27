/* Plays with beep.c and listens. See run.sh */
#include <stdio.h>
#include <math.h>
#include "beep.c"

static int fails;
static FILE *wav;
static void chk(const char *what, int ok) { if (!ok) { fails++; printf("FAIL %s\n", what); } }

static int call(int what, int a, int b, int c, int d, int e)
{
	struct sound s = {what, {a, b, c, d, e}};
	return sound_ioctl((void *)&s);
}
static int envelope(const int *v)
{
	struct sound s = {SOUND_ENVELOPE};
	for (int i = 0; i < 14; i++) s.a[i] = v[i];
	return sound_ioctl((void *)&s);
}

/* One tick: what the timer does and then 5 ms of samples. Returns how loud it was at
   most, and counts how often it went up */
static int ups, was, samples;
static int listen(int ticks)
{
	int top = 0;
	while (ticks--) {
		beep_tick();
		for (int i = clock_now / 4096 / 200; i--;) {
			int v;
			if (running) sound_sample();
			v = PWM.slice[5].cc & 0xffff;
			if (v != PWM.slice[5].cc >> 16) chk("both sides", 0);
			if (v > was) ups++;
			if (v > top) top = v;
			was = v;
			samples++;
			if (wav) { short s = v * 7; fwrite(&s, 2, 1, wav); }
		}
	}
	return top;
}
static double hertz(int ticks) { ups = 0; samples = 0; listen(ticks); return ups * (clock_now / 4096.0) / samples; }
static int near(double a, double b) { return fabs(a - b) <= b * .004 + 1.1; }
static int quiet_after(int limit) { int n = 0; while (listen(1) && n < limit) n++; return n; }

int main(int argc, char **argv)
{
	int i, n, v;
	char b[80];

	if (argc > 1) { wav = fopen(argv[1], "wb"); fwrite("RIFF\0\0\0\x7fWAVEfmt \x10\0\0\0\1\0\1\0\xfd\x8e\0\0\xfa\x1d\1\0\2\0\x10\0data\0\0\0\x7f", 1, 44, wav); }
	chk("quiet at first", listen(10) == 0 && !running && !ready);
	for (int fast = 0; fast < 2; fast++) {
		clock_now = fast ? 200000000 : 150000000;
		for (i = 0; i < 256; i += 5) {
			double want = 261.6256 * pow(2, (i - 53) / 48.), got;
			chk("note taken", call(SOUND_NOTE, 1 + i % 3, -15, i, 20, 0) == 0);
			listen(1);
			got = hertz(190);
			if (!near(got, want)) { sprintf(b, "pitch %d: %g and not %g Hz", i, got, want); chk(b, 0); }
			listen(12);
		}
	}
	clock_now = 150000000;
	chk("the PWM is left alone after it", !running && listen(1) == 0);
	/* length and loudness */
	for (i = 0; i <= 15; i++) {
		call(SOUND_NOTE, 2, -i, 100, 3, 0);
		v = 0; n = 0;
		for (int t = 0; t < 60; t++) { int l = listen(1); if (l) n++; if (l > v) v = l; }
		sprintf(b, "loudness %d: %d for %d ticks", i, v, n);
		chk(b, i ? v == levels[i] && n == 30 : v == 0);
	}
	chk("louder each", levels[15] > levels[14] && levels[2] > levels[1] && levels[15] == 1024);
	/* the queue: one plays, five wait */
	for (i = 0; i < 8; i++) { v = call(SOUND_NOTE, 3, -15, 50 + i * 4, 2, 0); if (i == 0) listen(1); if (i < 6 ? v != 0 : v != -1 || udata.u_error != EAGAIN) chk("queue", 0); }
	chk("no room", call(SOUND_ROOM, 3, 0, 0, 0, 0) == 0 && call(SOUND_ROOM, 1, 0, 0, 0, 0) == 5);
	listen(20); chk("room again", call(SOUND_ROOM, 3, 0, 0, 0, 0) == 1);
	n = quiet_after(400); sprintf(b, "all of the queue, %d", n); chk(b, n >= 97 && n <= 101);
	/* at once */
	call(SOUND_NOTE, 1, -15, 0, 200, 0); call(SOUND_NOTE, 1, -15, 0, 200, 0); listen(20);
	call(SOUND_NOTE, 1, -15, 101, 20, SOUND_NOW); listen(1); chk("flush", near(hertz(150), 523.25)); n = quiet_after(400); chk("flush, and no more after it", n < 60);
	/* three together */
	call(SOUND_NOTE, 1, -15, 53, 4, SOUND_SYNC(2)); chk("waits for others", listen(50) == 0);
	call(SOUND_NOTE, 2, -15, 69, 4, SOUND_SYNC(2)); chk("still waits", listen(50) == 0);
	call(SOUND_NOTE, 3, -15, 81, 4, SOUND_SYNC(2)); v = listen(3); listen(5); v = listen(30); chk("a chord", v == 3 * levels[15]);
	listen(5); chk("ends together", listen(1) == 0);
	/* envelopes */
	{ static const int up[] = {1, 1, 0,0,0, 0,0,0, 2,-1,-1,-4, 100,60}; int t, top = 0, at = 0; envelope(up);
	  call(SOUND_NOTE, 1, 1, 53, 20, 0);
	  for (t = 0; t < 200; t++) { listen(1); if (channels[1].loud > top) { top = channels[1].loud; at = t; } }
	  chk("attack", top == 100 && at >= 96 && at <= 101); chk("decay and sustain", channels[1].loud < 62 && channels[1].loud > 40);
	  listen(3); v = channels[1].loud; listen(10); chk("release", channels[1].loud <= v - 16 && channels[1].loud >= v - 24); listen(60); chk("faded out", !channels[1].playing && !running); }
	{ static const int bend[] = {2, 5, 8,-8,0, 3,3,0, 126,0,0,-126, 126,126}; int t, seen[32], hi = 0, lo = 255; envelope(bend);
	  call(SOUND_NOTE, 1, 2, 100, 20, 0); for (t = 0; t < 190; t++) { listen(1); v = (uint8_t)(channels[1].pitch + channels[1].bend); if (v > hi) hi = v; if (v < lo) lo = v; }
	  sprintf(b, "bends from %d to %d", lo, hi); chk(b, hi == 124 && lo == 100); listen(30); chk("ended", !running); }
	{ static const int once[] = {3, 128 + 1, 1,0,0, 30,0,0, 126,0,0,-126, 126,126}; envelope(once); call(SOUND_NOTE, 1, 3, 100, 20, 0); listen(150); chk("bend only once", channels[1].bend == 30); listen(100); }
	/* hold: fades on */
	call(SOUND_NOTE, 1, 1, 53, 10, 0); call(SOUND_NOTE, 1, 0, 0, 10, SOUND_HOLD); call(SOUND_NOTE, 1, -15, 101, 2, 0);
	listen(104); chk("hold fades", channels[1].playing && channels[1].envelope == 1 && channels[1].phase == 3); listen(110); chk("then the next", !running || channels[1].pitch == 101); listen(100);
	/* noise */
	{ static const double per[] = {520.8, 260.4, 130.2}; for (i = 0; i < 3; i++) { shift = 1; call(SOUND_NOTE, 0, -15, i, 20, 0); listen(1); double h = hertz(190); sprintf(b, "buzz %d: %g", i, h); chk(b, near(h, per[i])); listen(20); } }
	call(SOUND_NOTE, 0, -15, 4, 20, 0); listen(1); shift = 1; { double h = hertz(190); sprintf(b, "hiss: %g", h); chk(b, h > 1700 && h < 2200); } listen(20);
	/* beeps, also over a note */
	beep_ioctl(BEEP_ONCE); chk("beep", near(hertz(24), 1200)); listen(3); chk("its end", listen(1) == 0 && !running);
	beep_ioctl(BEEP_LOW); { double h = hertz(98); chk("low", h > 290 && h < 310); } listen(3); chk("its end", !running);
	beep_key(); chk("off", !running); beep_ioctl(BEEP_ON); beep_key(); listen(2); chk("key", running); listen(10); chk("key ends", !running);
	beep_network(); n = 0; for (i = 0; i < 40; i++) n += listen(1) > 0; chk("network: two notes", n >= 18 && n <= 21 && !running); beep_ioctl(BEEP_OFF);
	call(SOUND_NOTE, 1, -15, 53, 10, 0); listen(5); beep_ioctl(BEEP_ONCE); v = listen(20); chk("both", v == levels[15] + BEEP_LEVEL); listen(100); chk("quiet", !running);
	/* all at the loudest does not go round */
	for (i = 0; i < 4; i++) call(SOUND_NOTE, i, -128, 53 + 9 * i, 4, 0); beep_ioctl(BEEP_LOW); v = listen(40); chk("most", v <= 4095 && v > 4000); listen(120);
	/* without an end */
	call(SOUND_NOTE, 1, -15, 53, 255, 0); listen(3000); chk("has no end", running); call(SOUND_OFF, 0, 0, 0, 0, 0); listen(1); chk("off", !running && PWM.slice[5].cc == 0);
	call(SOUND_NOTE, 1, -15, 53, 255, 0); listen(500); ptab[1].p_status = P_ZOMBIE; listen(500); chk("ends with its program", !running); ptab[1].p_status = 1;
	call(SOUND_NOTE, 1, -15, 53, 5, SOUND_SYNC(3)); ptab[1].p_pid = 43; listen(500); chk("nobody comes to join it", !running && call(SOUND_ROOM, 1, 0, 0, 0, 0) == 5);
	chk("bad", call(9, 0, 0, 0, 0, 0) == -1 && call(SOUND_ENVELOPE, 0, 0, 0, 0, 0) == -1 && call(SOUND_ENVELOPE, 17, 0, 0, 0, 0) == -1);
	/* anything goes */
	for (i = 0; i < 60000; i++) { struct sound s; for (int k = 0; k < sizeof s; k++) ((uint8_t *)&s)[k] = rand(); s.what %= 40; if (s.what > 3) s.what = 1 + (rand() & 1); if (s.what == 2) s.a[0] = rand() % 18; sound_ioctl((void *)&s);
		beep_tick(); if (rand() % 50 == 0) beep_key(); if (running) sound_sample(); for (int k = 0; k < 4; k++) if (channels[k].loud < 0 || channels[k].count > 5) { chk("random", 0); i = 60000; } }
	printf("%d failures\n", fails);
	return fails != 0;
}
