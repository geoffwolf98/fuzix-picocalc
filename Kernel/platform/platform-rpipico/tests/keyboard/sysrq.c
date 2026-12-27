/* The emergency keys, through the real i2ckbd.c and sysrq.c. A tick is 5 ms */
#include <stdio.h>
#include <string.h>
#include "i2ckbd.h"
#include "../../sysrq.c"
#undef printf

static uint32_t now = 1000000;
static uint8_t reg;
static int asked, head, tail, restarts, bad, fail;
static uint16_t queue[256];
static char said[4000];

uint32_t time_us_32(void) { return now; }
void klog_putc(char c) { }
void log_when(uint32_t s) { }
static void say(const char *p) { strncat(said, p, sizeof(said) - strlen(said) - 1); }
static void restart_now(void) { restarts++; sysrq_let_go(); }

int i2c_write_timeout_us(i2c_inst_t *m, uint8_t a, const uint8_t *p, size_t n, bool s, unsigned t)
{ if (fail) return -1; reg = *p; asked = 1; return n; }
int i2c_read_timeout_us(i2c_inst_t *m, uint8_t a, uint8_t *p, size_t n, bool s, unsigned t)
{
	p[0] = p[1] = 0;
	if (asked && head != tail) { p[0] = queue[tail & 255] >> 8; p[1] = queue[tail++ & 255]; }
	asked = 0;
	return n;
}
#include "i2ckbd.c"

static int came;
static void ms(int n) { for (; n > 0; n -= 5) { int c; now += 5000; c = read_i2c_kbd(); if (c >= 0) came = c; sysrq_tick(); } }
static void ev(int state, int key) { queue[head++ & 255] = state << 8 | key; ms(60); }
#define CTRL 0xA5
#define SHIFT 0xA2
static void down(int key) { ev(1, CTRL); ev(1, SHIFT); ev(1, key); ms(300); ev(2, key); }
static void up(int key) { ev(3, key); ev(3, SHIFT); ev(3, CTRL); }
static void clear(void) { i2c_kbd_kill = sysrq_show = sysrq_todo = 0; restarts = 0; said[0] = 0; came = -1; ms(11000); said[0] = 0; }
static void is(const char *what, int ok) { if (!ok) { bad++; printf("BAD: %s\n", what); } }
static int nothing(void) { return !i2c_kbd_kill && !sysrq_show && !sysrq_todo && !restarts; }

int main(void)
{
	int form, k, i;
	init_i2c_kbd();
	for (form = 0; form < 2; form++) {
		/* F6 as such, or as Shift and F1 */
		int f = form ? 0x81 : 0x86, f10 = form ? 0x85 : 0x90;
		for (k = 0; k < 5; k++) {
			int key = k == 4 ? f10 : f + k;
			clear(); down(key); up(key); ms(6000);
			is("a tap does nothing", nothing());
		}
		clear(); down(f); ms(1000); is("F6 kills", i2c_kbd_kill && !sysrq_show && !sysrq_todo); i2c_kbd_kill = 0; ms(3000); is("only once", nothing()); up(f);
		clear(); down(f + 1); ms(1000); is("F7 shows", sysrq_show && !i2c_kbd_kill); up(f + 1);
		clear(); down(f + 2); ms(1000); is("F8 saves", sysrq_todo == SYSRQ_SAVE); up(f + 2);
		clear(); down(f + 3); ms(6000); is("F9 does nothing", nothing()); up(f + 3);

		clear(); down(f10); ms(1500); is("F10 asks", nothing() && strstr(said, "press Y")); up(f10); is("and waits", nothing());
		ev(1, 'y'); is("Y restarts", sysrq_todo == SYSRQ_RESTART && came == -1); ev(3, 'y');
		clear(); down(f10); ms(1500); up(f10); ev(1, 'n'); is("N cancels", nothing() && strstr(said, "Cancelled") && came == -1);
		ev(3, 'n'); ev(1, 'y'); is("Y is a letter again", nothing() && came == 'y'); ev(3, 'y');
		clear(); down(f10); ms(1500); up(f10); ms(10500); ev(1, 'y'); is("too late", nothing() && came == 'y'); ev(3, 'y');
		clear(); down(f10); ms(3000); is("not before 5 s", !restarts); ms(2500); is("5 s restarts", restarts == 1); up(f10);

		/* That it was let go got lost, and it never said that it is held */
		clear(); ev(1, CTRL); ev(1, SHIFT); ev(1, f10); ms(20000); is("a lost key can not restart", !restarts && !sysrq_todo); up(f10);
		/* Something else is pressed meanwhile */
		clear(); down(f10); ev(1, 'x'); ms(6000); is("another key ends it", nothing()); ev(3, 'x'); up(f10);
		/* Shift or Ctrl alone is let go */
		clear(); down(f10); ev(3, SHIFT); ms(6000); is("Shift ends it", nothing()); up(f10);
		clear(); down(f10); ev(3, CTRL); ms(6000); is("Ctrl ends it", nothing()); up(f10);
		/* The link to the keyboard fails */
		clear(); down(f10); fail = 1; ms(6000); fail = 0; is("a dead link ends it", nothing()); ms(200); up(f10);
	}
	/* Not without Ctrl, and Ctrl+F1 is for the screens */
	clear(); ev(1, SHIFT); ev(1, 0x86); ms(300); ev(2, 0x86); ms(2000); is("needs Ctrl", nothing() && came == 0x86); ev(3, 0x86); ev(3, SHIFT);
	clear(); ev(1, CTRL); ev(1, 0x81); ms(300); ev(2, 0x81); ms(2000); is("Ctrl+F1 is not ours", nothing() && came == 0x81); ev(3, 0x81); ev(3, CTRL);
	clear(); ev(1, CTRL); ev(1, SHIFT); ev(1, 'K'); ms(2000); is("Ctrl-Shift-K is gone", nothing() && came == 11); ev(3, 'K'); ev(3, SHIFT); ev(3, CTRL);
	printf("emergency keys: %d bad\n", bad);
	return bad != 0;
}
