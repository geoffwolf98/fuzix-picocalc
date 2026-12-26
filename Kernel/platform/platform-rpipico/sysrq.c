/*
 *	Emergency keys, all with Ctrl. F6 to F10 are Shift and F1 to F5. They have to be
 *	held for a second:
 *
 *	F6	kill the program in front
 *	F7	show what the kernel is doing
 *	F8	save everything to the card
 *	F10	save and restart, after a Y. Held for 5 seconds: restart at once
 *
 *	They are read in the timer interrupt, so they work while a program or the kernel
 *	is in a loop. For when even the timer has stopped there is the second core: it
 *	counts on, and if there was no tick for 5 seconds it rings the first core's
 *	doorbell. That is wired to the NMI, which di() can not hold off, and which shows
 *	where the first core is.
 */
#ifndef KEY_TEST
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include "globals.h"
#include "picosdk.h"
#include "lcdspi.h"
#include "klog.h"
#include "devtty.h"
#include <tty.h>
#include <hardware/watchdog.h>
#include <hardware/timer.h>
#if PICO_RP2350
#include <hardware/structs/sio.h>
#include <hardware/regs/m33_eppb.h>
#include <hardware/regs/intctrl.h>
#endif
#endif
#include "i2ckbd.h"
#include "sysrq.h"

#ifndef TICKSPERSEC
#define TICKSPERSEC 200
#endif

volatile uint8_t sysrq_todo;
volatile uint8_t sysrq_show;

static uint8_t hold;		/* the function key that is down, or 0 */
static uint8_t repeats;		/* the keyboard says itself that it is held */
static uint16_t held;		/* ticks */
static uint16_t asking;		/* ticks left to press Y */
static uint16_t waiting;	/* ticks that sysrq_todo was not done */

static void say(const char *p);
static void restart_now(void);

static uint_fast8_t function_key(uint_fast8_t key, bool shift)
{
	if (key >= 0x86 && key <= 0x8A)
		return key - 0x80;
	if (key == 0x90)
		return 10;
	if (shift && key >= 0x81 && key <= 0x85)
		return key - 0x80 + 5;
	return 0;
}

void sysrq_let_go(void)
{
	if (hold == 10 && held >= TICKSPERSEC)
		asking = 10 * TICKSPERSEC;
	hold = 0;
}

bool sysrq_key(uint_fast8_t state, uint_fast8_t key, bool ctrl, bool shift)
{
	uint_fast8_t f = function_key(key, shift);

	/* Which code comes for letting go depends on Shift, so any will do */
	if (state == 3) {
		sysrq_let_go();
		return false;
	}
	if (state == 2) {
		if (f && f == hold)
			repeats = 1;
		return false;
	}
	if (key >= 0xA1 && key <= 0xA5)		/* Shift and the like */
		return false;
	sysrq_let_go();
	if (asking && f != 10) {
		asking = 0;
		if (key == 'y' || key == 'Y') {
			say("Saving.\n");
			waiting = 0;
			sysrq_todo = SYSRQ_RESTART;
		} else
			say("Cancelled.\n");
		return true;
	}
	if (ctrl && (f == 6 || f == 7 || f == 8 || f == 10)) {
		asking = 0;
		hold = f;
		held = 0;
		repeats = 0;
		return true;
	}
	return false;
}

void sysrq_tick(void)
{
	if (asking && --asking == 0)
		say("Cancelled.\n");
	if (sysrq_todo && ++waiting == 5 * TICKSPERSEC)
		say("Can not save yet: the kernel is busy. To restart without saving,\n"
		    "hold Ctrl and F10 for 5 seconds.\n");
	if (!hold)
		return;
	if (held < 0xFFFF)
		held++;
	if (held == TICKSPERSEC) {
		switch (hold) {
		case 6:
			i2c_kbd_kill = 1;
			break;
		case 7:
			sysrq_show = 1;
			break;
		case 8:
			waiting = 0;
			if (!sysrq_todo)
				sysrq_todo = SYSRQ_SAVE;
			break;
		case 10:
			say("\nLet go and press Y to save and restart, any other key to cancel.\n"
			    "Keep holding to restart WITHOUT saving.\n");
		}
	}
	/* Had we missed that it was let go then it would not say that it is held */
	if (hold == 10 && held == 5 * TICKSPERSEC && repeats)
		restart_now();
}

#ifndef KEY_TEST

/* In any interrupt, even the NMI: nothing here waits for a lock */
static void say_char(uint8_t c)
{
	klog_putc(c);
	if (c == '\n')
		lcd_putc(lcd_shown(), '\r');
	lcd_putc(lcd_shown(), c);
}

static void say(const char *p)
{
	while (*p)
		say_char(*p++);
}

static void say_hex(const char *name, uint32_t v)
{
	int i;

	say(name);
	for (i = 28; i >= 0; i -= 4)
		say_char("0123456789abcdef"[(v >> i) & 15]);
}

static void say_num(const char *name, uint32_t v)
{
	char b[11], *p = b + 10;

	*p = 0;
	do
		*--p = '0' + v % 10;
	while (v /= 10);
	say(name);
	say(p);
}

static void restart_now(void)
{
	say("Restarting.\n");
	watchdog_hw->scratch[0] = 0;	/* not to the loader's menu */
	watchdog_reboot(0, 0, 0);
	for (;;);
}

void sysrq_work(void)
{
	uint_fast8_t what = sysrq_todo;
	uint_fast8_t err;

	if (!what)
		return;
	sysrq_todo = 0;
	/* We may be in the middle of somebody's system call */
	err = udata.u_error;
	sync();
	klog_flush();
	udata.u_error = err;
	say("Saved.\n");
	if (what == SYSRQ_RESTART)
		plt_reboot();
}

/* The kernel stack is behind udata. What was never used of it, in the program that
   runs now. A new program begins with a copy of its parent's. */
#define PAINT		0x5AFE57ACUL
#define STACK_END	((uint32_t *)PROGLOAD)

static uint32_t stack_never_used(void)
{
	uint32_t *p = (uint32_t *)(&udata + 1);
	uint32_t *start = p;

	while (p < STACK_END && *p == PAINT)
		p++;
	return (p - start) * 4;
}

static bool in_ram(uint32_t a)
{
	return !(a & 3) && a >= SRAM_BASE && a < SRAM_END;
}

/* Looks like a return address into the kernel */
static bool is_code(uint32_t a)
{
	extern char __flash_binary_end[], __data_start__[];

	return (a & 1) && ((a >= SRAM_BASE && a < (uint32_t)__data_start__) ||
		(a >= XIP_BASE && a < (uint32_t)__flash_binary_end));
}

static void say_where(struct exception_frame *eh)
{
	uint32_t *p = (uint32_t *)eh, *end;
	int n = 0;

	if (!in_ram((uint32_t)eh)) {
		say_hex("bad stack ", (uint32_t)eh);
		say("\n");
		return;
	}
	say_hex("pc ", eh->pc);
	say_hex(" lr ", eh->lr);
	say_hex(" sp ", (uint32_t)eh);
	say_num(" irq ", eh->psr & 0x1FF);
	end = (uint32_t)eh >= PROGBASE && (uint32_t)eh < PROGLOAD ? STACK_END : (uint32_t *)SRAM_END;
	say("\ncalls");
	for (p += 8; p < end && p < (uint32_t *)eh + 300 && n < 10; p++)
		if (is_code(*p)) {
			say_hex(" ", *p);
			n++;
		}
	say("\n");
}

static void say_name(ptptr p)
{
	int i;

	for (i = 0; i < sizeof(p->p_name) && p->p_name[i]; i++)
		say_char(p->p_name[i] >= ' ' && p->p_name[i] < 127 ? p->p_name[i] : '?');
}

static void say_programs(void)
{
	ptptr p = udata.u_ptab;

	if (p >= ptab && p < ptab_end) {
		say_num("program ", p->p_pid);
		say(" ");
		say_name(p);
		if (p->p_status != P_RUNNING)
			say(", nothing runs: all wait");
		else if (udata.u_insys)
			say_num(", in system call ", udata.u_callno);
		else
			say(", in its own code");
		say("\n");
	}
	say_num("ready ", nready);
	say_num(", swapping ", inswap);
	say_num(", memory free ", procmem - pagemap_mem_used());
	say_num("K, kernel stack never used ", stack_never_used());
	say("\n");
	/* What makes a keyboard look dead */
	if (i2c_kbd_alt)
		say("The keyboard says that Alt is down\n");
	for (int i = 1; i <= ttymap_count; i++)
		if (ttymap[i].drv == TTYDRV_LCD && ttymap[i].tty && (ttydata[i].flag & TTYF_STOP))
			say_num("Paused with Ctrl+S, Ctrl+Q goes on: screen ", ttymap[i].tty), say("\n");
	/* R is ready or runs, S sleeps, D sleeps for a device, T stopped, Z has ended */
	for (p = ptab; p < ptab_end; p++) {
		if (p->p_status == P_EMPTY)
			continue;
		say_num("", p->p_pid);
		say_char(p->p_status < 9 ? "-RRSDTFZN"[p->p_status] : '?');
		say_char(' ');
		say_name(p);
		say("  ");
	}
	say("\n");
}

void sysrq_report(struct exception_frame *eh)
{
	sysrq_show = 0;
	say("\n== What FUZIX is doing ==\n");
	say_programs();
	say_where(eh);
}

#if PICO_RP2350

#define BELL	(1UL << 7)
#define LIMIT	5000000		/* us without a tick */

static volatile uint32_t beats;
static volatile bool frozen;

/* The NMI, on a stack of its own (tricks.S) */
void sysrq_frozen(struct exception_frame *eh)
{
	uint32_t primask;

	__asm volatile ("mrs %0, primask" : "=r"(primask));
	sio_hw->doorbell_in_clr = BELL;
	__dsb();
	frozen = true;
	/* First what is needed most, as the rest may not work either */
	say("\n== FUZIX HAS STOPPED: please take a photo ==\n");
	say_where(eh);
	say_num("interrupts off ", primask);
	say_num(", timer armed ", timer_hw->armed & 1);
	say_num(" on ", timer_hw->inte & 1);
	say_num(" due ", timer_hw->ints & 1);
	say_num(", ticks ", beats);
	say("\n");
	say_programs();
	say("== If nothing works after this, switch off and on ==\n");
}

void sysrq_init(void)
{
	uint32_t *p;

	/* We are still on the other stack */
	for (p = (uint32_t *)(&udata + 1); p < STACK_END; p++)
		*p = PAINT;
	sio_hw->doorbell_in_clr = BELL;
	/* Of this core only */
	*(volatile uint32_t *)(EPPB_BASE + M33_EPPB_NMI_MASK0_OFFSET) = 1UL << SIO_IRQ_BELL;
}

void sysrq_count(void)
{
	beats++;
	if (frozen) {
		frozen = false;
		say("\n== It goes on ==\n");
	}
}

void sysrq_watch(void)
{
	static uint32_t last, since;
	static uint8_t rung;
	uint32_t now = beats, t = time_us_32();

	if (now != last || !now) {
		last = now;
		since = t;
		rung = 0;
		return;
	}
	if (rung == 0 && t - since > LIMIT) {
		rung = 1;
		sio_hw->doorbell_out_set = BELL;
	}
	/* If it is only the timer that was lost then this brings it back */
	if (rung == 1 && t - since > LIMIT + 1000000) {
		rung = 2;
		if (!is_spin_locked(spin_lock_instance(PICO_SPINLOCK_ID_TIMER)))
			hardware_alarm_force_irq(0);
	}
}

#else

void sysrq_init(void) { }
void sysrq_count(void) { }
void sysrq_watch(void) { }

#endif
#endif
