#ifndef DEVPTY_H
#define DEVPTY_H

/* Terminals for programs, such as sshd. What a program writes to the terminal
   /dev/tty8 is read from /dev/pty0, and what is written to /dev/pty0 is typed
   on /dev/tty8. The same for /dev/tty9 and /dev/pty1. */
#define PTY_FIRST (NUM_DEV_TTY - NUM_DEV_TTY_PTY + 1)	/* the terminal of pty0 */
#define PTY_MAJOR 8

#define PTY_CAN_READ 1
#define PTY_CAN_WRITE 2

/* The terminal's side, for devtty.c. n counts from 1 */
extern void pty_putc(uint8_t n, uint8_t c);
extern ttyready_t pty_ready(uint8_t n);
extern void pty_sleeping(uint8_t n);
extern int pty_getc(uint8_t n);

/* The program's side */
extern int ptm_open(uint_fast8_t minor, uint16_t flag);
extern int ptm_close(uint_fast8_t minor);
extern int ptm_read(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag);
extern int ptm_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag);
extern int ptm_ioctl(uint_fast8_t minor, uarg_t request, char *data);
extern uint_fast8_t ptm_can(uint_fast8_t minor);

extern volatile uint8_t pty_events;	/* changes with each byte that can be read */

static inline uint_fast8_t tty_can_read(uint_fast8_t minor)
{
	struct tty *t = &ttydata[minor];
	struct s_queue *q = &ttyinq[minor];
	uint8_t *p = q->q_head;
	int n = q->q_count;

	if (t->flag & TTYF_DEAD)
		return 1;
	if (!(t->termios.c_lflag & ICANON))
		return n != 0;
	/* A whole line? */
	while (n--) {
		if (*p == '\n' || *p == t->termios.c_cc[VEOF] || *p == t->termios.c_cc[VEOL])
			return 1;
		if (++p == q->q_base + q->q_size)
			p = q->q_base;
	}
	return 0;
}

#endif
