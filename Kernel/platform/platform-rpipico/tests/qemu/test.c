/*
 * Runs the real protect.S, protect.c, tricks.S and preempt.c on an emulated
 * Cortex-M33 with its MPU. First programs that go wrong or try to get out of their
 * memory: each has to be ended, with nothing of the kernel changed. Then two that
 * are switched and signalled in the middle of anything.
 *
 * The programs run without rights. Their code is in the "flash", as on the
 * PicoCalc, or in their memory, and their data is at UBASE.
 */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include "../../globals.h"
#include "../../preempt.h"

#define UBASE	PROGLOAD
#define UTOP	(PROGBASE + 65536)
#define SYST(n)	(*(volatile uint32_t *)(0xE000E010 + (n)))

uint8_t progbase[USERMEM] __attribute__((aligned(32)));
static uint8_t image[2][65536];
struct p_tab ptab[PTABSIZE];
struct p_tab *ptab_end = ptab + 2;
uint8_t inswap, need_resched;
uint16_t runticks;
uint8_t nready = 1;
struct tty ttydata[NUM_DEV_TTY + 1];
const struct termios ttydflt;
static int current;
static volatile uint32_t ticks_seen, switches, sigs, calls, badcalls, preempts;
extern uint32_t work(uint32_t seed, uint32_t *buf, uint32_t rounds);
extern void spin(volatile uint32_t *done);
extern char work_end[], __StackTop[];
extern void isr_svcall(void), isr_pendsv(void), isr_hardfault(void);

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
static void ring(void) { *(volatile uint32_t *)0xE000ED04 = 1UL << 31; }

/* ---- What a program can do ---- */
#define CALL(n) register uint32_t r0 asm("r0") = a; register uint32_t r1 asm("r1") = b; \
	asm volatile("svc %2" : "+r"(r0), "+r"(r1) : "i"(n) : "r2", "r3", "r12", "lr", "memory", "cc")
static uint32_t call_done(uint32_t a, uint32_t b) { CALL(2); return r0; }
static uint32_t call_report(uint32_t a, uint32_t b) { CALL(3); return r0; }
static uint32_t call_alive(uint32_t a, uint32_t b) { CALL(4); return r0; }
static uint32_t call_signal(uint32_t a, uint32_t b) { CALL(5); return r0; }

/* ---- Programs that go wrong ---- */
#define CANARY 0x600D600D
static volatile uint32_t secret = CANARY;
static volatile uint32_t secret_stack[64];
static int crash;
static uint32_t expect_panic;
static void kernel_code(void) { secret = 1; }
static void next_crash(void);
#define TOP	(*(volatile uint32_t *)(UBASE + 0x40))	/* the program's own copies */
enum { STACK_CRASHES = 32, CRASHES = 38 };
#define LOW	(UBASE + 0x4000)	/* for those the stack ends here, with CANARY below */
static void broken_handler(int s) { asm volatile("mov sp, %0\nbx %1" :: "r"(UBASE + 0x2004), "r"(0)); }
static void crasher(int which)
{
	volatile uint32_t *nowhere = (uint32_t *)0xF0000000;
	switch (which) {
	case 0: *nowhere = 1; asm volatile("dsb"); break;
	case 1: (void)*nowhere; break;
	case 2: asm volatile("udf #0"); break;
	case 3: ((void (*)(void))0xF0000001)(); break;
	case 4: ((void (*)(void))((uint32_t)UBASE + 0x100))(); break;	/* not thumb */
	case 5: asm volatile("mov sp, %0\npush {r0}" :: "r"(0xF0000000)); break;
	case 6: asm volatile("mov sp, %0\nudf #0" :: "r"(0)); break;
	case 7: asm volatile("ldm %0, {r1, r2}" :: "r"(UBASE + 1) : "r1", "r2"); break;
	case 8: asm volatile("cpsid i\nudf #0"); break;
	/* The kernel's memory: write, read, run */
	case 9: secret = 1; break;
	case 10: (void)secret; break;
	case 11: ((void (*)(void))(PROGBASE + 1))(); break;
	/* The kernel's part of its own, at both ends */
	case 12: *(volatile uint32_t *)PROGBASE = 0; break;
	case 13: *(volatile uint32_t *)(UBASE - 4) = 0; break;
	/* The next program */
	case 14: *(volatile uint32_t *)UTOP = 0; break;
	case 15: (void)*(volatile uint8_t *)UTOP; break;
	/* Half in, half out: QEMU lets that through, so selftest does it on the real one */
	case 16: *(volatile uint16_t *)(UTOP + 2) = 0; break;
	/* The flash, the MPU itself, the interrupt controller, a device */
	case 17: *(volatile uint32_t *)0x10000000 = 0; break;
	case 18: *(volatile uint32_t *)0xE000ED94 = 0; break;
	case 19: *(volatile uint32_t *)0xE000ED04 = 1UL << 31; break;
	case 20: (void)*(volatile uint32_t *)0x40000000; break;
	/* To get rights. The processor ignores this, so the write is the fault */
	case 21: asm volatile("msr control, %0\nisb" :: "r"(0)); secret = 1; break;
	case 22: asm volatile("msr msp, %0\nisb" :: "r"(UBASE + 0x3000)); secret = 1; break;
	/* The stack in the kernel, then a push, a system call, or wait for the timer */
	case 23: asm volatile("mov sp, %0\npush {r0-r7}" :: "r"(secret_stack + 32)); break;
	case 24: asm volatile("mov sp, %0\nsvc #4" :: "r"(secret_stack + 32)); break;
	case 25: asm volatile("mov sp, %0\nb ." :: "r"(secret_stack + 32)); break;
	/* The stack grows into udata */
	case 26: asm volatile("mov sp, %0\n1: push {r0-r7}\nb 1b" :: "r"(UBASE + 256)); break;
	/* The end of a signal that never was, with a frame in the kernel or bad */
	case 27: asm volatile("mov sp, %0\nsvc #0xfe" :: "r"(UTOP)); break;
	case 28: asm volatile("mov sp, %0\nsvc #0xfe" :: "r"(UBASE + 0x2004)); break;
	/* A frame of zeros and ones: goes to address -1 */
	case 29: { uint32_t *f = (uint32_t *)(UBASE + 0x2000); int i; for (i = 0; i < 32; i++) f[i] = 0xffffffff;
		asm volatile("mov sp, %0\nsvc #0xfe" :: "r"(f)); break; }
	/* No room on the stack for a signal */
	case 30: asm volatile("mov sp, %0\nsvc #5" :: "r"(UBASE + 32)); break;
	/* The FPU, which is not for programs */
	case 31: asm volatile(".fpu fpv5-sp-d16\nvmov.f32 s0, #1.0"); break;
	/* More stack than the program said: pushes, a large array, no room for what
	   the processor saves at a system call or the timer, or for a signal */
	case 32: asm volatile("mov sp, %0\n1: push {r0-r7}\nb 1b" :: "r"(LOW + 256)); break;
	case 33: asm volatile("mov sp, %0\nsub sp, sp, #0x1000\nstr r0, [sp]" :: "r"(LOW + 256)); break;
	case 34: asm volatile("mov sp, %0\nsvc #4" :: "r"(LOW + 8)); break;
	case 35: asm volatile("mov sp, %0\nsvc #4" :: "r"(LOW)); break;
	case 36: asm volatile("mov sp, %0\nb ." :: "r"(LOW + 8)); break;
	case 37: asm volatile("mov sp, %0\nsvc #5" :: "r"(LOW + 40)); break;
	}
	call_alive(which, 0);
	for (;;);
}

/* ---- The rest of the kernel ---- */
int kputchar(int c) { return 0; }
usize_t flashprog_room(uaddr_t a) { return 0; }
uaddr_t flashprog_in_file(uaddr_t a) { return a; }
volatile uint8_t sysrq_todo, sysrq_show;
static volatile uint32_t works, reports, nmis, nmi_pc, handlers;
void sysrq_work(void) { if (sysrq_todo) { sysrq_todo = 0; works++; } }
void sysrq_report(struct exception_frame *eh) { sysrq_show = 0; reports++; }
extern void isr_nmi(void);
void sysrq_frozen(struct exception_frame *eh) { nmis++; nmi_pc = eh->pc; }
void kprintf(const char *f, ...) { }
void kputs(const char *s) { }
/* strace is tested in tests/trace */
uint16_t tracer;
void trace_enter(void) { }
void trace_leave(void) { }
void trace_signal(uint8_t sig) { }
void panic(char *s) { put(s); quit(1); }
static uint32_t stack_now(void) { uint32_t sp; asm volatile("mov %0, sp" : "=r"(sp)); return sp; }
static int on_kernel_stack(void) { uint32_t sp = stack_now(); return sp >= (uint32_t)&udata + sizeof(u_data) && sp < PROGLOAD; }
static void begin(void);
static void check_kernel(const char *when)
{
	int i, bad = secret != CANARY || udata.u_ptab != ptab + current || udata.u_name[0] != 'T';
	for (i = 0; i < 64; i++)
		if (secret_stack[i] != CANARY)
			bad = 1;
	for (i = 0; i < 64; i++)
		if (((uint32_t *)UTOP)[i] != CANARY)
			bad = 1;
	if (bad) { put(when); num(": the kernel was changed by ", crash); quit(1); }
}
void doexit(uint16_t v)
{
	uint32_t ipsr, primask, control;
	asm volatile("mrs %0, ipsr\nmrs %1, primask\nmrs %2, control" : "=r"(ipsr), "=r"(primask), "=r"(control));
	if (v != SIGSEGV || !udata.u_insys || ipsr || primask || control || !on_kernel_stack()) {
		num("bad exit from crash ", crash); num("ipsr ", ipsr); num("control ", control); num("sp ", stack_now()); quit(1);
	}
	check_kernel("crash");
	if (crash >= STACK_CRASHES)
		for (int i = 1; i < 1025; i++)
			if (((uint32_t *)LOW)[-i] != CANARY) { num("below the stack, by ", crash); quit(1); }
	crash++;
	next_crash();
}
static void next_crash(void)
{
	int i;
	if (crash == CRASHES) {
		num("programs that crashed ", crash);
		SYST(0) = 0;
		/* It clears the memory this stack is in */
		asm volatile("mov sp, %0\nbx %1" :: "r"(__StackTop), "r"(begin));
	}
	udata.u_sp = (UTOP - 256) + (crash & 1) * 4;	/* also not on 8 */
	udata.u_stacklow = 0;
	if (crash >= STACK_CRASHES) {
		udata.u_stacklow = LOW;
		for (i = 1; i < 1025; i++)
			((uint32_t *)LOW)[-i] = CANARY;
	}
	udata.u_cursig = 0;
	udata.u_sigvec[SIGUSR1] = (void *)broken_handler;
	/* doexec() starts it with the number in no register: leave it there */
	*(uint32_t *)udata.u_sp = crash;
	extern void crash_start(void);
	doexec((uaddr_t)crash_start);
}
asm(".thumb_func\ncrash_start: ldr r0, [sp]\nbl crasher_c\n");
__attribute__((used)) void crasher_c(int n) { crasher(n); }

void fatal_exception_handler(struct extended_exception_frame *eh) { if (expect_panic) { if (eh->pc == (expect_panic & ~1) && eh->r4 == 0x4444) { put("kernel fault still reported\n"); quit(0); } put("bad report\n"); } num("FAULT ", eh->cause); num("pc ", eh->pc); num("sp ", eh->sp); num("crash ", crash); quit(1); }

/* What the kernel would do */
ptptr getproc(void) { if (nready > 1) current ^= 1; return ptab + current; }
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
static void handler(int s);
uint_fast8_t chksigs(void)
{
	udata.u_ptab->p_flags &= ~PFL_CHKSIG;
	if (++preempts % 3 == 0) {
		udata.u_cursig = SIGUSR1;
		/* The handler has to be set again each time */
		udata.u_sigvec[SIGUSR1] = (void *)handler;
		sigs++;
	}
	return udata.u_cursig;
}

struct data { uint32_t me, want, handled, alldone[2]; };
#define D ((volatile struct data *)(UBASE + 0x6000))
#define BUF ((uint32_t *)(UBASE + 0x7000))
static void handler(int s)
{
	/* A signal handler that dirties everything it may */
	if (s == SIGUSR1)
		D->handled++;
	asm volatile("mov r0,#1\nmov r1,#2\nmov r2,#3\nmov r3,#4\nmov r12,r3\nadds r0,r0,r0\n":::"r0","r1","r2","r3","r12","cc");
}
static int dones;
static uint32_t rounds_of[2], handled_of[2];
static void report(void);
static void quit_if_alive(void) { num("nothing stopped it: ", crash); quit(1); }
/* unix_syscall() switches when the slice has run out, as the real one */
void unix_syscall(void)
{
	udata.u_error = 0;
	if (!on_kernel_stack()) { put("system call on another stack\n"); quit(1); }
	switch (udata.u_callno) {
	case 1:
		calls++;
		udata.u_retval = udata.u_argn + 1;
		break;
	case 2: {
		int me = udata.u_ptab - ptab;
		badcalls += udata.u_argn;
		rounds_of[me] = udata.u_argn1;
		handled_of[me] = D->handled;
		if (++dones == 2) {
			D->alldone[0] = D->alldone[1] = 1;
			volatile struct data *o = (volatile struct data *)(image[!me] + ((uint32_t)D - PROGBASE));
			o->alldone[0] = o->alldone[1] = 1;
		}
		udata.u_retval = 0;
		break;
	}
	case 3: report(); break;
	case 4: quit_if_alive(); break;
	case 5: udata.u_cursig = SIGUSR1; udata.u_retval = 0; return;
	default: num("bad call ", udata.u_callno); quit(1);
	}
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
	/* Interrupts have the kernel's stack, whatever the program did to its own */
	if (stack_now() < (uint32_t)&udata + sizeof(u_data) || (stack_now() >= PROGLOAD && stack_now() < UTOP)) { put("interrupt on the program's stack\n"); quit(1); }
	udata.u_ininterrupt = 1;
	ticks_seen++; runticks++;
	if (ticks_seen % 5 == 0 && nready > 1)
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

/* The two programs. Their work runs from their memory, the rest from the flash */
typedef uint32_t (*workfn)(uint32_t, uint32_t *, uint32_t);
static void program(void)
{
	uint32_t me = D->me, want = D->want, n, bad = 0;
	workfn w = me ? work : (workfn)(UBASE + 0x1001);
	for (n = 0; n < 60; n++) {
		if (w(me * 7919 + 1, BUF, 3000) != want)
			bad++;
		register uint32_t r0 asm("r0") = n * 5;
		register uint32_t r1 asm("r1") = 77;
		register uint32_t r2 asm("r2") = 22, r3 asm("r3") = 33, r12 asm("r12") = 12;
		asm volatile("svc #1" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3), "+r"(r12) :: "memory", "cc");
		if (r0 != n * 5 + 1 || r1 != 0 || r2 != 22 || r3 != 33 || r12 != 12)
			bad++;
	}
	call_done(bad, n);
	/* A loop with no system call, so only pre-emption lets the other finish */
	spin(D->alldone);
	call_report(0, 0);
	for (;;);
}
static void report(void)
{
	num("ticks ", ticks_seen); num("switches ", switches); num("signals ", sigs);
	num("system calls ", calls); num("wrong results ", badcalls);
	num("rounds 0: ", rounds_of[0]); num("rounds 1: ", rounds_of[1]);
	num("asked to save ", works); num("reports ", reports);
	num("signals handled ", handled_of[0] + handled_of[1]);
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
	/* All but the last few signals have run their handler, each once */
	if (handled_of[0] + handled_of[1] + 40 < sigs || handled_of[0] + handled_of[1] > sigs) { put("signals lost\n"); badcalls++; }
	if (secret != CANARY)
		badcalls++;
	if (!(badcalls || rounds_of[0] != 60 || rounds_of[1] != 60 || switches < 100 || sigs < 100 || calls != 120)) {
		extern char kernel_udf[];
		expect_panic = (uint32_t)kernel_udf;
		udata.u_insys = 1;
		asm volatile("ldr r4, =0x4444\n.global kernel_udf\n.thumb_func\nkernel_udf: udf #1" ::: "r4");
	}
	quit(1);
}
int main(void)
{
	int i;
	*(volatile uint32_t *)0xE000ED88 = 0xF00000;	/* the FPU is on, as the SDK has it */
	preempt_init();
	protect_init();
	for (i = 0; i < 64; i++)
		((uint32_t *)UTOP)[i] = secret_stack[i] = CANARY;
	udata.u_ptab = ptab;
	udata.u_name[0] = 'T';
	ptab[0].p_status = P_RUNNING; ptab[0].p_pid = 2; ptab[0].p_top = UTOP; ptab[0].p_priority = 3;
	ptab[1].p_top = UTOP; ptab[1].p_priority = 3; ptab[1].p_pid = 3;
	SYST(4) = 5000; SYST(8) = 0; SYST(0) = 7;
	next_crash();
}
/* The first time that a program is switched to */
static void first_run(void)
{
	udata.u_sp = UTOP - 1024;
	udata.u_stacklow = UTOP - 2048;	/* enough for all that it does */
	doexec((uaddr_t)program);
}
static void begin(void)
{
	int i, k;
	nready = 2;
	ticks_seen = 0;
	udata.u_cursig = 0;
	for (i = 0; i < 2; i++) {
		memset(progbase, 0, 65536);
		udata.u_ptab = ptab + i;
		ptab[i].p_status = P_READY;
		for (k = 0; k < NSIGS; k++)
			udata.u_sigvec[k] = 0;
		udata.u_sigvec[SIGUSR1] = (void *)handler;
		memcpy((void *)(UBASE + 0x1000), (void *)((uint32_t)work & ~1), work_end - (char *)((uint32_t)work & ~1));
		D->me = i;
		D->want = work(i * 7919 + 1, BUF, 3000);
		/* What switchin takes: pid, r8-r11, r4-r7, pc */
		uint32_t *sp = (uint32_t *)(PROGLOAD - 40);
		memset(sp, 0, 40); sp[9] = (uint32_t)first_run;
		udata.u_sp = (uaddr_t)sp;
		memcpy(image[i], progbase, 65536);
	}
	memcpy(progbase, image[0], 65536);
	current = 0;
	ptab[0].p_status = P_RUNNING;
	udata.u_ptab = ptab;
	SYST(4) = 5000; SYST(8) = 0; SYST(0) = 7;
	asm volatile("mov sp, %0\nbx %1" :: "r"(PROGLOAD), "r"(first_run));
	for (;;);
}
__attribute__((section(".vectors"), used)) static void *const vectors[16] = {
	__StackTop, main, isr_nmi, isr_hardfault, isr_hardfault, isr_hardfault, isr_hardfault, isr_hardfault,
	0, 0, 0, isr_svcall, 0, 0, isr_pendsv, systick };
