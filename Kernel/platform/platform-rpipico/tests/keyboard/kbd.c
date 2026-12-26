/* A pretend keyboard chip: see run.sh */
#include <stdio.h>
#include <stdlib.h>
#include "i2ckbd.h"

static uint32_t now = 1000000;
static uint8_t reg, percent;
static int asked, fail, early, head, tail, queue[64];

uint32_t time_us_32(void) { return now; }
void klog_putc(char c) { }
bool sysrq_key(uint_fast8_t s, uint_fast8_t k, bool c, bool h) { return false; }
void sysrq_let_go(void) { }

int i2c_write_timeout_us(i2c_inst_t *m, uint8_t a, const uint8_t *p, size_t n, bool s, unsigned t)
{
	static uint32_t last;
	if (now - last < I2C_KBD_GAP) early++;
	last = now;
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
	return bad;
}
