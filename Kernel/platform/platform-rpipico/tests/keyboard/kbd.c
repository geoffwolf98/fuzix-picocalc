/* A pretend keyboard chip: see run.sh */
#include <stdio.h>
#include <stdlib.h>
#include "i2ckbd.h"

static uint32_t now = 1000000;
static uint8_t reg, percent;
/* A chip whose side of the link is stuck. It starts that again each 2.5 s, which works
   only if nothing has been on the wires for a while (100 ms here) */
static int stuck;
static uint32_t traffic, restarted;
static int is_stuck(void)
{
	if (stuck && now - restarted > 2500000) {
		restarted = now;
		if (now - traffic > 100000) stuck = 0;
	}
	return stuck;
}
static void tick(void) { now += 5000; is_stuck(); }
static int asked, fail, early, head, tail, queue[64];

uint32_t time_us_32(void) { return now; }
void klog_putc(char c) { }
void log_when(uint32_t s) { }
bool sysrq_key(uint_fast8_t s, uint_fast8_t k, bool c, bool h) { return false; }
void sysrq_let_go(void) { }

int i2c_write_timeout_us(i2c_inst_t *m, uint8_t a, const uint8_t *p, size_t n, bool s, unsigned t)
{
	static uint32_t last;
	if (now - last < I2C_KBD_GAP) early++;
	last = now;
	traffic = now;
	if (is_stuck()) return -1;
	if (fail && rand() % fail == 0) return -1;
	reg = *p;
	asked = 1;
	return n;
}

int i2c_read_timeout_us(i2c_inst_t *m, uint8_t a, uint8_t *p, size_t n, bool s, unsigned t)
{
	/* These failures come before the chip gives the key away */
	if (fail && rand() % fail == 0) return -2;
	p[0] = p[1] = 0;
	if (!asked) return n;
	asked = 0;
	if (reg == 0x0B) { p[0] = reg; p[1] = percent; }
	else if (reg == 0x01) p[1] = 0x16;
	else if (reg == 0x09 && head != tail) { p[0] = 1; p[1] = queue[tail++ % 64]; }
	return n;
}

int main(void)
{
	int round, bad = 0;
	for (round = 0; round < 3; round++) {
		int i, sent = 0, got = 0, wrong = 0, asks = 0, answers = 0, pending = 0, c, r;
		int want[64];
		fail = round == 0 ? 0 : round == 1 ? 50 : 6;
		head = tail = 0;
		init_i2c_kbd();
		for (i = 0; i < 400000 || got < sent; i++) {
			now += 5000;
			if (i < 400000 && rand() % 20 == 0 && head - tail < 60) {
				want[sent % 64] = queue[head++ % 64] = 'a' + rand() % 26;
				sent++;
			}
			if (i < 399000 && !pending && rand() % 30 == 0) {
				percent = rand() % 101 | (rand() & 128);
				i2c_kbd_ask_battery();
				if (i2c_kbd_battery() != -1) wrong++;
				pending = 1; asks++;
			}
			/* Now and then the version, in between */
			if (i % 500 == 0) i2c_kbd_ask_version();
			if (i % 500 == 499 && i2c_kbd_version() != (fail ? i2c_kbd_version() == -1 ? -1 : 0x16 : 0x16)) wrong++;
			c = read_i2c_kbd();
			if (c != -1) {
				if (got >= sent || c != want[got % 64]) wrong++;
				got++;
			}
			if (pending && (r = i2c_kbd_battery()) != -1) {
				if (r != percent) wrong++;
				answers++; pending = 0;
			}
			/* A failed answer is not asked for again: the program gives up */
			if (pending && ++pending > 400) pending = 0;
			if (i > 1000000) { wrong++; break; }
		}
		printf("1 in %d fails: %d keys sent, %d came, battery %d asked %d answered, %d wrong, %d too early\n",
			fail, sent, got, asks, answers, wrong, early);
		if (wrong || early || got != sent || !answers || !fail && answers != asks) bad = 1;
	}
	/* Caps lock, shift and the like are no characters */
	fail = 0;
	for (round = 0; round < 6; round++) {
		static const uint8_t none[] = { 0xC1, 0xA1, 0xA2, 0xA3, 0xA5, 'x' };
		int c = -1, i;
		queue[head++ % 64] = none[round];
		for (i = 0; i < 20 && c == -1; i++) { now += 5000; c = read_i2c_kbd(); }
		i2c_kbd_ctrl = i2c_kbd_alt = i2c_kbd_shift = 0;	/* let go */
		if (c != (round < 5 ? -1 : 'x')) { printf("key %x gives %x\n", none[round], c); bad = 1; }
	}
	/* It gets stuck, and has to come back by itself */
	fail = 0;
	for (round = 0; round < 50; round++) {
		uint32_t from;
		int c = -1, i;
		for (i = rand() % 100; i--;) { tick(); read_i2c_kbd(); }
		stuck = 1; restarted = from = now; asked = 0;
		queue[head++ % 64] = 'k';
		while (c == -1 && now - from < 60000000) { tick(); c = read_i2c_kbd(); }
		if (c != 'k' || now - from > 10000000) { printf("stuck for %u ms\n", (now - from) / 1000); bad = 1; break; }
	}
	printf("got stuck %d times\n", round);
	return bad;
}
