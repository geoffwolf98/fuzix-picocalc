/*
 * Memory protection, with the MPU of the Cortex-M33.
 *
 * A program runs without rights: it can not change how the processor works, and
 * of the memory it has only what the MPU opens. That is its own part, from
 * PROGLOAD to p_top, and the flash, to read and run. The kernel, the memory of
 * the others (which is above p_top, or in the swap) and the hardware are
 * closed. Whatever else it touches is a fault, and fault_handler() in preempt.c
 * ends it. The kernel has rights, for which all is open as always.
 *
 * A program whose file says how much stack it needs is also stopped when it uses
 * more, before that runs into its data: the processor compares each new stack
 * pointer with PSPLIM.
 *
 * protect.S has the ways in and out. The end of the program's memory is set each
 * time that a program goes on.
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include "globals.h"
#include "trace.h"
#include "dcp.h"
#ifdef CONFIG_PROTECT

#define MPU_CTRL	(*(volatile uint32_t *)0xE000ED94)
#define MPU_RNR		(*(volatile uint32_t *)0xE000ED98)
#define MPU_RBAR	(*(volatile uint32_t *)0xE000ED9C)
#define MPU_RLAR	(*(volatile uint32_t *)0xE000EDA0)
#define MPU_MAIR0	(*(volatile uint32_t *)0xE000EDC0)
#define CPACR		(*(volatile uint32_t *)0xE000ED88)

#define ALL_WRITE	(1 << 1)
#define ALL_READ	(3 << 1)
#define FLASH		0x10000000
#define FLASH_LAST	0x103FFFFF

#define SIGNAL_RETURN	0xfe		/* svc, see signal_return in protect.S */
#define THUMB		(1UL << 24)
#define PADDED		(1UL << 9)	/* 4 bytes more, as the stack was not on 8 */

extern void signal_return(void);
extern void back_to_program(struct exception_frame *eh) NORETURN;

void protect_init(void)
{
	MPU_CTRL = 0;
	MPU_MAIR0 = 0xAAFF;		/* 0 is RAM, 1 the flash with its cache */
	MPU_RNR = 1;
	MPU_RBAR = FLASH | ALL_READ;
	MPU_RLAR = (FLASH_LAST & ~31UL) | (1 << 1) | 1;
	/* protect.S sets the end of this one and turns it on: it stays selected */
	MPU_RNR = 0;
	MPU_RBAR = PROGLOAD | ALL_WRITE;
	MPU_RLAR = 0;
	/* All else is only for the kernel */
	MPU_CTRL = 4 | 1;
	/* So are the FPU, whose registers nobody saves, and the other coprocessors, but
	   for number 4, which calculates with doubles: see dcp.h */
	CPACR = (CPACR & 0x55555555) | 3 << 8;
	asm volatile("dsb\nisb");
}

/* The program broke its own stack */
static void crash(void)
{
	char name[sizeof(udata.u_name) + 1];

	udata.u_insys = 1;
	memcpy(name, udata.u_name, sizeof(udata.u_name));
	name[sizeof(udata.u_name)] = 0;
	kprintf("%s (%d) crashed: bad stack\n", name, udata.u_ptab->p_pid);
	doexit(SIGSEGV);
}

/* Each way back to a program comes by here, after it was made the one to go on */
static void stack_limit(void)
{
	asm volatile("msr psplim, %0" :: "r"(udata.u_stacklow));
}

/* If a signal has come: the program goes on in its handler, with what it did
   until now below that on the stack. The handler ends in signal_return. */
struct exception_frame *deliver_signal(struct exception_frame *eh)
{
	uint8_t sig = udata.u_cursig;
	struct exception_frame *n = eh - 1;
	uint32_t fn;

	stack_limit();
	if (!sig)
		return eh;
	fn = (uint32_t)udata.u_sigvec[sig];
	/* Semantics for now: signal delivery clears handler. */
	udata.u_sigvec[sig] = 0;
	udata.u_cursig = 0;
	if (fn <= (uint32_t)SIG_IGN)
		return eh;
	if ((uint32_t)n < PROGLOAD || (uint32_t)n < udata.u_stacklow || (uint32_t)eh > udata.u_ptab->p_top)
		crash();
	if (tracer)
		trace_signal(sig);
	memset(n, 0, sizeof(*n));
	n->r0 = sig;
	n->lr = (uint32_t)signal_return | 1;
	n->pc = fn & ~1UL;
	n->psr = fn & 1 ? THUMB : 0;
	return n;
}

/* The handler is done: back to what was before it */
static struct exception_frame *after_signal(struct exception_frame *eh)
{
	uint32_t at = (uint32_t)(eh + 1) + (eh->psr & PADDED ? 4 : 0);

	if ((at & 7) || at < PROGLOAD || at < udata.u_stacklow || at + sizeof(*eh) > udata.u_ptab->p_top)
		crash();
	eh = (struct exception_frame *)at;
	/* The program can write this */
	eh->psr = (eh->psr & ~0x1FFUL) | THUMB;
	return eh;
}

/* A program did an svc. Returns with what it goes on. */
struct exception_frame *program_call(struct exception_frame *eh)
{
	uint8_t call = *(uint8_t *)(eh->pc - 2);
	struct dcp dcp;

	if (call == SIGNAL_RETURN)
		return deliver_signal(after_signal(eh));
	/* Only a signal handler can come here with a calculation under way */
	dcp_aside(&dcp);

	udata.u_callno = call;
	udata.u_argn = eh->r0;
	udata.u_argn1 = eh->r1;
	udata.u_argn2 = eh->r2;
	udata.u_argn3 = eh->r3;
	udata.u_insys = 1;

	if (tracer)
		trace_enter();
	unix_syscall();

	eh->r0 = udata.u_retval;
	eh->r1 = udata.u_error;
	if (tracer)
		trace_leave();
	ei();
	udata.u_insys = 0;
	dcp_back(&dcp);
	return deliver_signal(eh);
}

/* Start a program, on the stack that it was given */
void doexec(uaddr_t entry)
{
	uint32_t sp = (uint32_t)udata.u_sp;
	struct exception_frame *eh = (struct exception_frame *)(sp & ~7UL) - 1;
	struct dcp dcp;

	dcp_aside(&dcp);	/* what an ended program left is of no use */
	memset(eh, 0, sizeof(*eh));
	eh->pc = entry & ~1UL;
	eh->psr = THUMB | (sp & 4 ? PADDED : 0);
	stack_limit();
	udata.u_insys = 0;	/* This way out misses the system call return */
	back_to_program(eh);
}
#endif
