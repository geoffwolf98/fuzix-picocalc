/* devpty.c between a program on the terminal and one at its other end */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include "devtty.h"
#include "devpty.h"
extern int printf(const char *, ...), rand(void), atoi(const char *), fflush(void *);
extern void srand(unsigned), exit(int);

uint8_t progbase[USERMEM] __attribute__((aligned(8)));
struct s_queue ttyinq[NUM_DEV_TTY + 1];
tcflag_t termios_mask[NUM_DEV_TTY + 1];
static uint8_t store[NUM_DEV_TTY + 1][TTYSIZ];
static int bad, checks, sig, siggrp, sleeps;
static void (*other)(void);	/* what the rest does while we sleep */

#define T PTY_FIRST
usize_t valaddr(const uint8_t *p, usize_t n, uint_fast8_t w) { return n; }
usize_t valaddr_r(const uint8_t *p, usize_t n) { return n; }
usize_t valaddr_w(const uint8_t *p, usize_t n) { return n; }
void wakeup(void *p) {}
void sgrpsig(uint16_t g, uint_fast8_t s) { if (g) { sig = s; siggrp = g; } }
void ssig(ptptr p, uint_fast8_t s) {}
uint_fast8_t chksigs(void) { return 0; }
uint8_t nready = 1; uint16_t runticks;
void switchout(void) {}
void ptimer_insert(void) {}
void kputchar(uint_fast8_t c) {}
void kprintf(const char *f, ...) {}
void tty_setup(uint_fast8_t m, uint_fast8_t f) {}
int tty_carrier(uint_fast8_t m) { return 1; }
void tty_sleeping(uint_fast8_t m) { pty_sleeping(m - T + 1); }
void tty_data_consumed(uint_fast8_t m) {}
void tty_putc(uint_fast8_t m, uint_fast8_t c) { pty_putc(m - T + 1, c); }
ttyready_t tty_writeready(uint_fast8_t m) { return pty_ready(m - T + 1); }
void psleep(void *p)
{
	void (*o)(void) = other;
	if (!o || ++sleeps > 100000) { printf("FAIL  asleep for ever\n"); fflush(0); exit(1); }
	if (udata.u_ininterrupt) { printf("FAIL  asleep in an interrupt\n"); fflush(0); exit(1); }
	other = 0; { usize_t n = udata.u_count, d = udata.u_done; uint8_t *b = udata.u_base; o(); udata.u_count = n; udata.u_done = d; udata.u_base = b; }
	other = o;
}
int psleep_flags_io(void *p, uint_fast8_t f)
{
	if (f & O_NDELAY) { if (!udata.u_done) { udata.u_done = -1; udata.u_error = EAGAIN; } return -1; }
	psleep(p); return 0;
}
int psleep_flags(void *p, uint_fast8_t f) { if (f & O_NDELAY) { udata.u_error = EAGAIN; return -1; } psleep(p); return 0; }

static void ok(int good, const char *what) { checks++; if (!good) { bad++; printf("FAIL  %s (error %d)\n", what, udata.u_error); } }
static int io(int (*f)(uint_fast8_t, uint_fast8_t, uint_fast8_t), int m, void *b, int n, int flag)
{
	udata.u_base = b; udata.u_count = n; udata.u_done = 0; udata.u_error = 0;
	return (int)f(m, 1, flag);
}
#define mr(b, n) io(ptm_read, 0, b, n, O_NDELAY)
#define mw(b, n) io(ptm_write, 0, b, n, O_NDELAY)
#define tr(b, n) io(tty_read, T, b, n, O_NDELAY)
#define tw(b, n) io(tty_write, T, b, n, O_NDELAY)
static uint8_t out[40000], in[40000], g1[40000], g2[40000];
static int got1;
static void drain(void) { int n = mr(g1 + got1, 1 + rand() % 200); if (n > 0) got1 += n; }

int main(int argc, char **argv)
{
	uint8_t b[2000];
	int i, n, a1, a2, b1, b2;
	srand(atoi(argv[1]));
	static struct p_tab me; udata.u_ptab = &me;
	for (i = 1; i <= NUM_DEV_TTY; i++) { ttyinq[i].q_base = ttyinq[i].q_head = ttyinq[i].q_tail = store[i]; ttyinq[i].q_size = TTYSIZ; ttyinq[i].q_wakeup = TTYSIZ / 2; }
	ok(ptm_open(NUM_DEV_TTY_PTY, 0) == -1 && udata.u_error == ENODEV, "no such pty");
	ok(ptm_open(0, 0) == 0 && ptm_open(1, 0) == 0, "open");
	ok(ptm_open(0, 0) == -1 && udata.u_error == EBUSY, "only once");
	ok(mr(b, 9) == -1 && udata.u_error == EAGAIN && ptm_can(0) == PTY_CAN_WRITE, "nobody there yet is not the end");
	ok(tty_open(T, O_NOCTTY) == 0, "terminal"); ttydata[T].pgrp = 77;
	/* a line, with echo */
	ok(mw("lx\bs\r", 5) == 5 && (n = tr(b, 100)) == 3 && !memcmp(b, "ls\n", 3), "a line with a correction");
	n = mr(b, 100); ok(n == 8 && !memcmp(b, "lx\b \bs\r\n", 8), "its echo");
	ok(tw("a\nb", 3) == 3 && mr(b, 100) == 4 && !memcmp(b, "a\r\nb", 4), "output");
	ok(mw("abc\003", 4) == 4 && sig == SIGINT && siggrp == 77 && tr(b, 9) == -1, "Ctrl-C"); mr(b, 100);
	/* a full screen does not stop who types */
	n = 0; while ((i = tw("0123456789", 10)) > 0) n += i;
	ok(n == 512 && mw("k", 1) == 1 && mw("\003", 1) == 1, "typing with a full ring");
	sig = 0; mw("\003", 1); ok(sig == SIGINT, "Ctrl-C with a full ring");
	while (mr(b, 100) > 0); tr(b, 10);
	/* no end of a line: too much is thrown away */
	memset(b, 'z', 600); ok(mw(b, 600) == 600 && ptm_can(0) & PTY_CAN_WRITE, "a line without end");
	mw("\025", 1); while (mr(b, 2000) > 0);
	/* raw, both ways, and the terminal's writer sleeps when it must */
	ttydata[T].termios.c_lflag = 0; ttydata[T].termios.c_oflag = 0; ttydata[T].termios.c_iflag = 0; ttydata[T].termios.c_cc[VMIN] = 1; clrq(&ttyinq[T]);
	for (i = 0; i < 40000; i++) { out[i] = rand(); in[i] = rand(); }
	for (a1 = a2 = b1 = b2 = i = 0; (a2 < 40000 || b2 < 40000) && i < 2000000; i++) {
		int most = 1 + rand() % 300;
		#define least(x, y) ((x) < (y) ? (x) : (y))
		switch (rand() & 3) {
		case 0: if (a1 < 40000 && (n = tw(out + a1, least(most, 40000 - a1))) > 0) a1 += n; break;
		case 1: if (a2 < 40000 && (n = mr(g1 + a2, least(most, 40000 - a2))) > 0) a2 += n; break;
		case 2: if (b1 < 40000 && (n = mw(in + b1, least(most, 40000 - b1))) > 0) b1 += n; break;
		case 3: if (b2 < 40000 && (n = tr(g2 + b2, least(most, 40000 - b2))) > 0) b2 += n; break;
		}
	}
	ok(a2 == 40000 && !memcmp(out, g1, 40000), "raw output"); ok(b2 == 40000 && !memcmp(in, g2, 40000), "raw input");
	memset(g1, 0, sizeof(g1)); other = drain; sleeps = 0; got1 = 0;
	ok(io(tty_write, T, out, 30000, 0) == 30000, "a writer that waits"); other = 0;
	while (got1 < 30000 && (n = mr(g1 + got1, 500)) > 0) got1 += n;
	ok(got1 == 30000 && !memcmp(out, g1, 30000) && sleeps > 10, "and loses nothing");
	/* the size */
	{ struct winsize w = { 40, 100 }; ptm_ioctl(0, TIOCSWINSZ, (char *)&w); ok(ttydata[T].winsize.ws_row == 40 && sig == SIGWINCH, "size"); }
	/* the program ends: first what it said, then the end */
	tw("bye", 3); tty_close(T);
	ok(mr(b, 100) == 3 && ptm_can(0) & PTY_CAN_READ && mr(b, 100) == 0 && !udata.u_error, "the end");
	ptm_close(0);
	ok(ptm_open(0, 0) == 0 && ttydata[T].termios.c_lflag & ICANON, "again, with fresh settings");
	/* the line is cut */
	tty_open(T, O_NOCTTY); ttydata[T].pgrp = 78; sig = 0; ptm_close(0);
	ok(siggrp == 78 && tr(b, 9) == -1 && udata.u_error == ENXIO && tw("x", 1) == -1, "hangup");
	ok(ptm_open(0, 0) == -1 && udata.u_error == EBUSY, "not while the old one is there");
	/* A login: who starts a group of its own and then opens the terminal gets the Ctrl-C.
	   Who still has another terminal does not */
	{ static struct cinode in; tty_close(T); ptm_open(0, 0); me.p_pgrp = 55; me.p_pid = 55;
	me.p_tty = 1; tty_open(T, O_NOCTTY); tty_post(&in, T, O_NOCTTY); tty_open(T, 0); tty_post(&in, T, 0); ok(!ttydata[T].pgrp, "has another terminal");
	me.p_tty = 0; tty_open(T, 0); tty_post(&in, T, 0); tty_close(T); tty_close(T); sig = siggrp = 0;
	mw("\003", 1); ok(sig == SIGINT && siggrp == 55 && me.p_tty == T && udata.u_ctty == &in, "Ctrl-C after a login"); me.p_tty = 0; ptm_close(0); }
	tty_close(T); ok(ptm_open(0, 0) == 0 && tty_open(T, O_NOCTTY) == 0 && tw("x", 1) == 1, "then it is");
	printf("%d checks, %d bad\n", checks, bad);
	return bad != 0;
}
