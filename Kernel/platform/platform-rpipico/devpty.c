/*
 *	Pseudo terminals. See devpty.h
 */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include "devpty.h"

extern const struct termios ttydflt;

#define RING 512		/* a power of 2 */

struct pty {
	uint16_t head, tail;	/* they only go up: head - tail bytes are in it */
	uint8_t used;
	uint8_t opened;		/* the terminal had a user: without one it has ended */
	uint8_t ring[RING];
};

static struct pty ptys[NUM_DEV_TTY_PTY];
volatile uint8_t pty_events;

#define terminal(p) (PTY_FIRST + ((p) - ptys))

static uint_fast8_t count_users(struct pty *p)
{
	uint_fast8_t n = ttydata[terminal(p)].users;

	if (n)
		p->opened = 1;
	return n;
}

/* From a program that writes, or an echo from the one that types. Without room, or
   anybody to read it, it is gone: only an echo comes without asking pty_ready() */
void pty_putc(uint8_t n, uint8_t c)
{
	struct pty *p = ptys + n - 1;
	irqflags_t irq = di();

	if (p->used && (uint16_t)(p->head - p->tail) < RING) {
		p->ring[p->head++ & (RING - 1)] = c;
		pty_events++;
		wakeup(p);
	}
	irqrestore(irq);
}

ttyready_t pty_ready(uint8_t n)
{
	struct pty *p = ptys + n - 1;

	return p->used && (uint16_t)(p->head - p->tail) >= RING ? TTY_READY_LATER : TTY_READY_NOW;
}

/* ptm_read() wakes who waits for room */
void pty_sleeping(uint8_t n)
{
	used(n);
}

int pty_getc(uint8_t n)
{
	used(n);
	return -1;		/* ptm_write() types */
}

/* No room for a key until the program reads. Without a whole line it never would:
   then tty_inproc() throws away what is too much, as on any terminal */
static uint_fast8_t full(uint_fast8_t t)
{
	return ttyinq[t].q_count >= ttyinq[t].q_size - 2 && tty_can_read(t);
}

static struct pty *get(uint_fast8_t minor)
{
	if (minor >= NUM_DEV_TTY_PTY) {
		udata.u_error = ENODEV;
		return NULL;
	}
	return ptys + minor;
}

int ptm_open(uint_fast8_t minor, uint16_t flag)
{
	struct pty *p = get(minor);

	used(flag);
	if (!p)
		return -1;
	/* One at a time, and not while somebody of the last time is still there */
	if (p->used || ttydata[terminal(p)].users) {
		udata.u_error = EBUSY;
		return -1;
	}
	p->head = p->tail = 0;
	p->opened = 0;
	p->used = 1;
	clrq(&ttyinq[terminal(p)]);
	ttydata[terminal(p)].flag = 0;
	memcpy(&ttydata[terminal(p)].termios, &ttydflt, sizeof(struct termios));
	ttydata[terminal(p)].winsize.ws_row = 24;
	ttydata[terminal(p)].winsize.ws_col = 80;
	return 0;
}

/* The line is cut */
int ptm_close(uint_fast8_t minor)
{
	struct pty *p = ptys + minor;
	irqflags_t irq = di();

	p->used = 0;
	p->tail = p->head;
	tty_hangup(terminal(p));
	wakeup(&ttydata[terminal(p)]);
	irqrestore(irq);
	return 0;
}

int ptm_read(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag)
{
	struct pty *p = ptys + minor;
	uint8_t c;
	irqflags_t irq;

	used(rawflag);
	if (!valaddr_w(udata.u_base, udata.u_count))
		return -1;
	while (udata.u_done < udata.u_count) {
		irq = di();
		if (p->head == p->tail) {
			if (udata.u_done || (!count_users(p) && p->opened)) {
				irqrestore(irq);
				break;
			}
			if (psleep_flags_io(p, flag)) {
				irqrestore(irq);
				return udata.u_done;
			}
			irqrestore(irq);
			continue;
		}
		c = p->ring[p->tail++ & (RING - 1)];
		irqrestore(irq);
		if (uputc(c, udata.u_base) < 0)
			return -1;
		udata.u_base++;
		udata.u_done++;
	}
	wakeup(&ttydata[terminal(p)]);
	return udata.u_done;
}

int ptm_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag)
{
	struct pty *p = ptys + minor;
	struct s_queue *q = &ttyinq[terminal(p)];
	irqflags_t irq;
	int c;

	used(rawflag);
	if (!valaddr_r(udata.u_base, udata.u_count))
		return -1;
	while (udata.u_done < udata.u_count) {
		c = ugetc(udata.u_base);
		if (c < 0)
			return -1;
		irq = di();
		/* tty_read() wakes q_count when it has taken something. A key that stops
		   the program goes in always: that is what one types when it hangs */
		while (full(terminal(p)) && c != 3 && c != 28) {
			if (psleep_flags_io(&q->q_count, flag)) {
				irqrestore(irq);
				return udata.u_done;
			}
		}
		/* As if from an interrupt: its echo must not wait for room in the ring,
		   which only our caller can make */
		udata.u_ininterrupt = 1;
		tty_inproc(terminal(p), c);
		udata.u_ininterrupt = 0;
		irqrestore(irq);
		udata.u_base++;
		udata.u_done++;
	}
	return udata.u_done;
}

int ptm_ioctl(uint_fast8_t minor, uarg_t request, char *data)
{
	return tty_ioctl(PTY_FIRST + minor, request, data);
}

/* For devnet_wait() */
uint_fast8_t ptm_can(uint_fast8_t minor)
{
	struct pty *p = ptys + minor;
	uint_fast8_t n = count_users(p);

	return (p->head != p->tail || (!n && p->opened) ? PTY_CAN_READ : 0) |
		(full(terminal(p)) ? 0 : PTY_CAN_WRITE);
}
