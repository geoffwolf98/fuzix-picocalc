/*
 * Runs the real tricks.S and preempt.c on an emulated Cortex-M33, with two
 * programs that are switched and signalled in the middle of anything.
 */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include "../../globals.h"
#include "../../preempt.h"

#define UBASE	PROGLOAD
#define SYST(n)	(*(volatile uint32_t *)(0xE000E010 + (n)))

uint8_t progbase[USERMEM] __attribute__((aligned(8)));
static uint8_t image[2][65536];
struct p_tab ptab[PTABSIZE];
struct p_tab *ptab_end = ptab + 2;
uint8_t inswap, need_resched;
uint16_t runticks;
uint8_t nready = 2;
struct tty ttydata[NUM_DEV_TTY + 1];
const struct termios ttydflt;
static int current;
static volatile uint32_t ticks_seen, switches, sigs, calls, badcalls, preempts;
extern uint32_t work(uint32_t seed, uint32_t *buf, uint32_t rounds);
extern void spin(volatile uint32_t *done);
extern char work_end[];
extern void isr_svcall(void), isr_pendsv(void), isr_hardfault(void);
extern void syscall_handler(struct svc_frame *eh);

static void semi(int op, const void *arg)
{
	register int r0 asm("r0") = op;
	register const void *r1 asm("r1") = arg;
	asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
}
static void put(const char *s) { semi(4, s); }
static void num(const char *n, uint32_t v)
{
	char b[12]; int i = 11; b[i] = 0;
	do b[--i] = '0' + v % 10; while (v /= 10);
	put(n); put(b + i); put("\n");
}
static void quit(int bad) { put(bad ? "FAILED\n" : "passed\n"); semi(0x18, (void *)(bad ? 0x20023 : 0x20026)); for (;;); }
/* Programs that go wrong, each in its own way. Then the kernel does. */
extern char __StackTop[];
static int crash;
static uint32_t crash_pc, expect_panic, crash_reg;
static void next_crash(void);
#define CRASHES 9
static void crasher(void)
{
	volatile uint32_t *nowhere = (uint32_t *)0xF0000000;
	switch (crash) {
	case 0: *nowhere = 1; asm volatile("dsb"); break;
	case 1: (void)*nowhere; break;
	case 2: asm volatile("udf #0"); break;
	case 3: ((void (*)(void))0xF0000001)(); break;
	case 4: ((void (*)(void))((uint32_t)UBASE + 0x100))(); break;	/* not thumb */
	case 5: asm volatile("mov sp, %0\npush {r0}" :: "r"(0xF0000000)); break;
	case 6: asm volatile("mov sp, %0\nudf #0" :: "r"(0)); break;
	case 7: asm volatile("ldm %0, {r1, r2}" :: "r"(UBASE + 1) : "r1", "r2"); break;
	case 8: asm volatile("cpsid i\nudf #0"); break;
	}
	put("no fault\n"); quit(1);
}
int kputchar(int c) { return 0; }
/* flashprog.c has a test of its own */
usize_t flashprog_room(uaddr_t a) { return 0; }
uaddr_t flashprog_in_file(uaddr_t a) { return a; }
/* sysrq.c: the real one needs the chip */
volatile uint8_t sysrq_todo, sysrq_show;
static volatile uint32_t works, reports, nmis, nmi_pc;
void sysrq_work(void) { if (sysrq_todo) { sysrq_todo = 0; works++; } }
void sysrq_report(struct exception_frame *eh) { sysrq_show = 0; reports++; }
extern void isr_nmi(void);
void sysrq_frozen(struct exception_frame *eh) { nmis++; nmi_pc = eh->pc; }
static void ring(void) { *(volatile uint32_t *)0xE000ED04 = 1UL << 31; }
void kprintf(const char *f, ...) { }
void doexit(uint16_t v)
{
	uint32_t ipsr, primask, sp;
	asm volatile("mrs %0, ipsr\nmrs %1, primask\nmov %2, sp" : "=r"(ipsr), "=r"(primask), "=r"(sp));
	if (v != SIGSEGV || !udata.u_insys || ipsr || primask ||
	    sp < (uint32_t)&udata + sizeof(u_data) || sp >= PROGLOAD) {
		num("bad exit from crash ", crash); num("ipsr ", ipsr); num("sp ", sp); quit(1);
	}
	crash++;
	next_crash();
}
static void begin(void);
static void next_crash(void)
{
	if (crash == CRASHES) {
		num("programs that crashed ", crash);
		/* It clears the memory this stack is in */
		asm volatile("mov sp, %0\nbx %1" :: "r"(__StackTop), "r"(begin));
	}
	udata.u_insys = 0;
	asm volatile("mov sp, %0\nbx %1" :: "r"(PROGLOAD + PROGSIZE - 4096), "r"(crasher));
}
void fatal_exception_handler(struct extended_exception_frame *eh) { if (expect_panic) { if (eh->pc == (expect_panic & ~1) && eh->r4 == 0x4444) { put("kernel fault still reported\n"); quit(0); } put("bad report\n"); } num("FAULT ", eh->cause); num("pc ", eh->pc); num("sp ", eh->sp); quit(1); }

/* What the kernel would do */
ptptr getproc(void) { current ^= 1; return ptab + current; }
void contextswitch(ptptr p)
{
	int old = udata.u_ptab - ptab;
	if (old != p - ptab) {
		switches++;
		memcpy(image[old], progbase, 65536);
		memcpy(progbase, image[p - ptab], 65536);
	}
}
void clonecurrentprocess(ptptr p) { }
void makeproc(ptptr p, u_data *u) { }
void wakeup(void *p) { }
void ssig(ptptr p, uint_fast8_t s) { }
uint_fast8_t chksigs(void)
{
	udata.u_ptab->p_flags &= ~PFL_CHKSIG;
	if (++preempts % 3 == 0)
		udata.u_cursig = SIGUSR1;
	return udata.u_cursig;
}
static int handler(int s)
{
	/* A signal handler that dirties everything it may */
	sigs++;
	udata.u_sigvec[SIGUSR1] = (void *)(UBASE + 0x4001);
	asm volatile("mov r0,#1\nmov r1,#2\nmov r2,#3\nmov r3,#4\nmov r12,r3\nadds r0,r0,r0\n":::"r0","r1","r2","r3","r12","cc");
	return s;
}
/* unix_syscall() switches when the slice has run out, as the real one */
void unix_syscall(void)
{
	calls++;
	udata.u_retval = udata.u_argn + 1;
	udata.u_error = 0;
	di();
	if (runticks >= udata.u_ptab->p_priority && nready > 1) {
		udata.u_ptab->p_status = P_READY;
		plt_switchout();
	}
	ei();
}
#ifndef SEED
#define SEED 1
#endif
static uint32_t rnd = SEED;
void systick(void)
{
	udata.u_ininterrupt = 1;
	ticks_seen++; runticks++;
	if (ticks_seen % 5 == 0)
		udata.u_ptab->p_flags |= PFL_CHKSIG;
	udata.u_ininterrupt = 0;
	if (ticks_seen % 7 == 0) sysrq_todo = 1;
	if (ticks_seen % 11 == 0) sysrq_show = 1;
	if (ticks_seen % 13 == 0) ring();
	preempt_tick();
	rnd = rnd * 1103515245 + 12345;
	SYST(4) = 3000 + (rnd >> 16) % 4001;	/* never at the same place */
	SYST(8) = 0;
}

/* The program: runs from its own copy, as the kernel looks at the PC */
typedef uint32_t (*workfn)(uint32_t, uint32_t *, uint32_t);
static volatile uint32_t done[2], result[2];
static void program(void)
{
	ei();
	uint32_t me = *(volatile uint32_t *)(UBASE + 0x6000);
	workfn w = (workfn)(UBASE + 0x1001);
	uint32_t want = *(volatile uint32_t *)(UBASE + 0x6004), n;
	for (n = 0; n < 60; n++) {
		if (w(me * 7919 + 1, (uint32_t *)(UBASE + 0x7000), 3000) != want)
			badcalls++;
		register uint32_t r0 asm("r0") = n * 5;
		register uint32_t r1 asm("r1") = 77;
		asm volatile("svc #1" : "+r"(r0), "+r"(r1) :: "r2", "r3", "r12", "lr", "memory", "cc");
		if (r0 != n * 5 + 1 || r1 != 0)
			badcalls++;
		result[me]++;
	}
	done[me] = 1;
	/* A loop with no system call, so only pre-emption lets the other finish */
	((void (*)(volatile uint32_t *))(UBASE + 0x5001))(done);
	num("ticks ", ticks_seen); num("switches ", switches); num("signals ", sigs);
	num("system calls ", calls); num("wrong results ", badcalls);
	num("rounds 0: ", result[0]); num("rounds 1: ", result[1]);
	num("asked to save ", works); num("reports ", reports);
	{
		/* The bell gets through with interrupts off, and all registers survive */
		uint32_t before = nmis, ok;
		extern char rung_here[];
		asm volatile("cpsid i\nmov r4, #77\nstr %2, [%1]\ndsb\n.global rung_here\n.thumb_func\nrung_here: isb\nnop\nnop\nmov %0, r4\ncpsie i"
			: "=&r"(ok) : "r"(0xE000ED04), "r"(1UL << 31) : "r4", "memory");
		num("bells ", nmis);
		if (ok != 77 || nmis != before + 1 || before < 10 || works < 10 || reports < 10 ||
		    nmi_pc - ((uint32_t)rung_here & ~1) + 4 > 16) { num("bad bell ", nmi_pc); badcalls++; }
	}
	if (!(badcalls || result[0] != 60 || result[1] != 60 || switches < 100 || sigs < 100 || calls != 120)) {
		extern char kernel_udf[];
		expect_panic = (uint32_t)kernel_udf;
		udata.u_insys = 1;
		asm volatile("ldr r4, =0x4444\n.global kernel_udf\n.thumb_func\nkernel_udf: udf #1" ::: "r4");
	}
	quit(1);
}
int main(void)
{
	preempt_init();
	udata.u_ptab = ptab;
	ptab[0].p_status = P_RUNNING; ptab[0].p_pid = 2;
	next_crash();
}
static void begin(void)
{
	int i;
	for (i = 0; i < 2; i++) {
		memset(progbase, 0, 65536);
		udata.u_ptab = ptab + i;
		ptab[i].p_status = P_READY; ptab[i].p_priority = 3; ptab[i].p_pid = i + 2;
		udata.u_sigvec[SIGUSR1] = (void *)(UBASE + 0x4001);
		memcpy((void *)(UBASE + 0x1000), (void *)((uint32_t)work & ~1), work_end - (char *)((uint32_t)work & ~1));
		memcpy((void *)(UBASE + 0x4000), (void *)((uint32_t)handler & ~1), 256);
		memcpy((void *)(UBASE + 0x5000), (void *)((uint32_t)spin & ~1), 32);
		*(uint32_t *)(UBASE + 0x6000) = i;
		*(uint32_t *)(UBASE + 0x6004) = work(i * 7919 + 1, (uint32_t *)(UBASE + 0x7000), 3000);
		/* A first frame for switchin: pid, r8-r11, r4-r7, pc */
		uint32_t *sp = (uint32_t *)(PROGLOAD + PROGSIZE - 4096 - 40);
		memset(sp, 0, 40); sp[9] = (uint32_t)program;
		udata.u_sp = (uaddr_t)sp;
		udata.u_insys = 0;
		memcpy(image[i], progbase, 65536);
	}
	memcpy(progbase, image[0], 65536);
	ptab[0].p_status = P_RUNNING;
	SYST(4) = 5000; SYST(8) = 0; SYST(0) = 7;
	asm volatile("mov sp, %0\ncpsie i\nbx %1" :: "r"(PROGLOAD + PROGSIZE - 4096), "r"(program));
	for (;;);
}
__attribute__((section(".vectors"), used)) static void *const vectors[16] = {
	__StackTop, main, isr_nmi, isr_hardfault, isr_hardfault, isr_hardfault, isr_hardfault, isr_hardfault,
	0, 0, 0, isr_svcall, 0, 0, isr_pendsv, systick };
