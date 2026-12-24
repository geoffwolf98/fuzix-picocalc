/*
 * Take the processor away from a program that makes no system calls.
 *
 * The timer interrupt asks for a PendSV, which has the lowest priority, so it
 * runs when every other interrupt is done and the program's registers are on
 * the top of its stack. isr_pendsv (tricks.S) then sends the processor
 * to a piece of kernel code that reschedules and handles signals, just like
 * the end of a system call, and finally returns through the untouched frame.
 */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include "globals.h"
#include "preempt.h"

#define ICSR		(*(volatile uint32_t *)0xE000ED04)
#define ICSR_PENDSVSET	(1UL << 28)
#define SHPR3		(*(volatile uint32_t *)0xE000ED20)

void preempt_init(void)
{
	/* PendSV must never interrupt another interrupt */
	SHPR3 |= 0xFFUL << 16;
}

/* At the end of the timer interrupt */
void preempt_tick(void)
{
	if (!udata.u_insys && !inswap)
		ICSR = ICSR_PENDSVSET;
}

/* From isr_pendsv, with what the processor saved on the stack. Only a program
   running its own code, on its own stack, can be stopped: the way in and out
   of a system call also runs with u_insys clear. */
int preempt_wanted(struct exception_frame *eh)
{
	uint32_t sp = (uint32_t)eh;

	if (udata.u_insys || inswap || !udata.u_ptab)
		return 0;
	if (eh->pc < PROGLOAD || eh->pc >= PROGTOP)
		return 0;
	if (sp < PROGLOAD + 256 || sp >= PROGTOP)
		return 0;
	if (udata.u_cursig || (udata.u_ptab->p_flags & PFL_CHKSIG))
		return 1;
	return nready > 1 && runticks >= udata.u_ptab->p_priority;
}

/* On the kernel stack and out of the interrupt. The same steps as the end of
   unix_syscall() */
void preempt_handler(void)
{
	udata.u_insys = 1;
	need_resched = 0;
	di();
	if (nready > 1 && runticks >= udata.u_ptab->p_priority) {
		udata.u_ptab->p_status = P_READY;
		plt_switchout();
	}
	ei();
	chksigs();
	ei();
	udata.u_insys = 0;
}

static uint8_t is_alive(ptptr p)
{
	return p->p_status != P_EMPTY && p->p_status < P_ZOMBIE;
}

static uint8_t has_child(ptptr parent)
{
	ptptr p;

	for (p = ptab; p < ptab_end; p++)
		if (is_alive(p) && p->p_pptr == parent && p != parent)
			return 1;
	return 0;
}

/*
 * The emergency key: kill what is running in front, whatever it does about
 * signals. That is each program on this terminal with no children of its own,
 * leaving out the login shell. Background jobs ignore SIGINT, so those go only
 * if there is nothing else. Called from the timer interrupt.
 */
void kill_foreground(uint_fast8_t minor)
{
	struct tty *t = &ttydata[minor];
	uint_fast8_t all, killed = 0;
	ptptr p;

	for (all = 0; all < 2 && !killed; all++) {
		for (p = ptab; p < ptab_end; p++) {
			if (!is_alive(p) || p->p_tty != minor)
				continue;
			if (p->p_pid == 1 || !p->p_pptr || p->p_pptr->p_pid == 1)
				continue;
			if (!all && (p->p_sig[0].s_ignored & (1 << SIGINT)))
				continue;
			if (has_child(p))
				continue;
			ssig(p, SIGKILL);
			killed = 1;
		}
	}
	if (killed) {
		/* It had no chance to put the terminal back */
		tcflag_t cflag = t->termios.c_cflag;
		memcpy(&t->termios, &ttydflt, sizeof(struct termios));
		t->termios.c_cflag = cflag;
		t->flag &= ~(TTYF_STOP | TTYF_DISCARD);
		wakeup(&t->flag);
	}
}
