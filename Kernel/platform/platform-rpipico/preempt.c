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
#include <printf.h>
#include "globals.h"
#include "preempt.h"
#include "sysrq.h"
#include "dcp.h"

#define ICSR		(*(volatile uint32_t *)0xE000ED04)
#define ICSR_PENDSVSET	(1UL << 28)
#define SHPR3		(*(volatile uint32_t *)0xE000ED20)

#define CFSR		(*(volatile uint32_t *)0xE000ED28)
#define HFSR		(*(volatile uint32_t *)0xE000ED2C)
#define SHCSR		(*(volatile uint32_t *)0xE000ED24)
#define STACK_OVERFLOW	(1UL << 20)	/* in CFSR */
#define SVC_PENDING	(1UL << 15)	/* in SHCSR */
#define MMFAR		(*(volatile uint32_t *)0xE000ED34)
#define BFAR		(*(volatile uint32_t *)0xE000ED38)
#ifndef THIS_CORE
#define THIS_CORE	(*(volatile uint32_t *)0xD0000000)
#endif

/* For a program that had no chance to put its terminal back */
static void reset_tty(uint_fast8_t minor)
{
	struct tty *t = &ttydata[minor];
	tcflag_t cflag = t->termios.c_cflag;

	memcpy(&t->termios, &ttydflt, sizeof(struct termios));
	t->termios.c_cflag = cflag;
	t->flag &= ~(TTYF_STOP | TTYF_DISCARD);
	wakeup(&t->flag);
}

/* Code of a program there, not of the kernel */
#ifdef CONFIG_FLASH_PROGRAMS
#define in_flash(a)	(flashprog_room(a) != 0)
#else
#define in_flash(a)	0
#define flashprog_in_file(a) (a)
#endif

void preempt_init(void)
{
	/* PendSV must never interrupt another interrupt */
	SHPR3 |= 0xFFUL << 16;
}

/* At the end of the timer interrupt */
void preempt_tick(void)
{
	if ((!udata.u_insys && !inswap) || sysrq_show)
		ICSR = ICSR_PENDSVSET;
}

/* From isr_pendsv, with what the processor saved on the stack. Only a program
   running its own code, on its own stack, can be stopped: the way in and out
   of a system call also runs with u_insys clear. */
#ifdef CONFIG_PROTECT
int preempt_wanted(struct exception_frame *eh, int program)
#else
int preempt_wanted(struct exception_frame *eh)
#endif
{
	if (sysrq_show)
		sysrq_report(eh);
	if (udata.u_insys || inswap || !udata.u_ptab)
		return 0;
#ifdef CONFIG_PROTECT
	/* The processor knows what it was */
	if (!program)
		return 0;
#else
	uint32_t sp = (uint32_t)eh;

	if ((eh->pc < PROGLOAD || eh->pc >= PROGTOP) && !in_flash(eh->pc))
		return 0;
	if (sp < PROGLOAD + 256 || sp >= PROGTOP)
		return 0;
#endif
	if (sysrq_todo || udata.u_cursig || (udata.u_ptab->p_flags & PFL_CHKSIG))
		return 1;
	return nready > 1 && runticks >= udata.u_ptab->p_priority;
}

/* On the kernel stack and out of the interrupt. The same steps as the end of
   unix_syscall() */
void preempt_handler(void)
{
	struct dcp dcp;

	dcp_aside(&dcp);
	udata.u_insys = 1;
	need_resched = 0;
	sysrq_work();
	di();
	if (nready > 1 && runticks >= udata.u_ptab->p_priority) {
		udata.u_ptab->p_status = P_READY;
		plt_switchout();
	}
	ei();
	chksigs();
	ei();
	dcp_back(&dcp);
	udata.u_insys = 0;
}

/*
 * A program that goes wrong must not take the system with it. isr_hardfault
 * asks fault_in_program() whose fault it was. If it was a program's then the
 * interrupt ends in fault_handler(), which finishes that program.
 */
static uint32_t fault_pc, fault_lr;
static uint32_t fault_address, fault_has_address, fault_stack;

/* An address in the program as it is in its file */
static uint32_t in_file(uint32_t a)
{
	if (in_flash(a))
		return flashprog_in_file(a);
	return a >= PROGLOAD && a < PROGTOP ? a - PROGLOAD : a;
}

int fault_in_program(struct exception_frame *eh, uint32_t exc_return)
{
	uint32_t sp = (uint32_t)eh;
	ptptr p = udata.u_ptab;

	/* An interrupt or the kernel */
	if (!(exc_return & 8) || udata.u_insys || udata.u_ininterrupt || inswap)
		return 0;
	/* The other core only runs kernel code */
	if (THIS_CORE != 0)
		return 0;
#ifdef CONFIG_PROTECT
	if (!(exc_return & 4))
		return 0;
#endif
	/* Has our own data survived? */
	if (p < ptab || p >= ptab_end || p->p_status != P_RUNNING)
		return 0;
#ifndef CONFIG_PROTECT
	/* Without init there is no system */
	if (p->p_pid <= 1)
		return 0;
#endif

	fault_pc = fault_lr = 0;
	if (!(sp & 3) && sp >= PROGLOAD && sp <= PROGTOP - sizeof(*eh)) {
		fault_pc = in_file(eh->pc);
		fault_lr = in_file(eh->lr);
	}
#if PICO_RP2350
	fault_stack = CFSR & STACK_OVERFLOW;
	/* What the processor saves had no room then */
	if (fault_stack && sp == (udata.u_stacklow))
		fault_pc = fault_lr = 0;
	/* A system call whose frame did not fit would still come, after all this */
	SHCSR &= ~SVC_PENDING;
	/* The address that it is not allowed to use, or that does not exist */
	fault_has_address = CFSR & 0x8080;
	fault_address = (CFSR & 0x80) ? MMFAR : BFAR;
	/* Forget the reason, or the next fault shows it too */
	CFSR = CFSR;
	HFSR = HFSR;
#endif
	return 1;
}

/* On the kernel stack and out of the interrupt */
void fault_handler(void)
{
	char name[sizeof(udata.u_name) + 1];

	udata.u_insys = 1;
	ei();
	memcpy(name, udata.u_name, sizeof(udata.u_name));
	name[sizeof(udata.u_name)] = 0;
	kprintf("%s (%d) crashed: pc=%p lr=%p", name, udata.u_ptab->p_pid,
		fault_pc, fault_lr);
	if (fault_has_address)
		kprintf(", not its memory: %p", fault_address);
	if (fault_stack)
		kputs(", more stack used than it has");
	kputs("\n");
#ifdef CONFIG_PROTECT
	if (udata.u_ptab->p_pid <= 1)
		panic("init is gone");
#endif
	if (udata.u_ptab->p_tty && !(udata.u_ptab->p_sig[0].s_ignored & (1 << SIGINT)))
		reset_tty(udata.u_ptab->p_tty);
	doexit(SIGSEGV);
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
		reset_tty(minor);
	}
}
