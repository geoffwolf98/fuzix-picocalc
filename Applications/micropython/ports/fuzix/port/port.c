/* What is between MicroPython and FUZIX: memory, terminal and clock */
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <syscalls.h>
#include <unistd.h>
#include "py/runtime.h"
#include "py/gc.h"
#include "py/mphal.h"
#include "py/cstack.h"
#include "shared/readline/readline.h"
#include "shared/runtime/gchelper.h"
#include "port/fuzix.h"

/* FUZIX gives a program 4 kB of stack, above everything else. This is the last of
   what is below it, so the stack can grow into it. build.sh looks if it is. */
char python_more_stack[PYTHON_STACK] __attribute__((common, aligned(8)));

/* A program can get 320 kB, with 1.5 kB for the kernel in that. The code counts,
   unless it is in the flash. */
#define MOST	((320 - 4) * 1024)

size_t gc_get_max_new_split(void)
{
	extern char __text_start[], __data_start[], __bss_end[];
	char *top = sbrk(0);
	char *from = __text_start < __bss_end && (size_t)(__bss_end - __text_start) < MOST ? __text_start : __data_start;
	long left = MOST - (top - from) - 16;

	return left < 1024 ? 0 : left;
}

/* As shared/runtime/gchelper_thumb2.s, which is for another processor */
__attribute__((naked)) uintptr_t gc_helper_get_regs_and_sp(uintptr_t *regs)
{
	asm volatile("stmia r0, {r4-r11}\n mov r1, sp\n str r1, [r0, #32]\n mov r0, sp\n bx lr");
}

void gc_collect(void)
{
	gc_collect_start();
	gc_helper_collect_regs_and_stack();
	gc_collect_end();
}

/* ---- Output. A line at a time, or as much as there is for a file. */
static char out[256];
static unsigned outn;
static signed char out_tty = -1;

void fuzix_flush(void)
{
	unsigned at = 0;
	int n;

	while (at < outn) {
		n = write(1, out + at, outn - at);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		at += n;
	}
	outn = 0;
}

mp_uint_t mp_hal_stdout_tx_strn(const char *s, size_t len)
{
	size_t i;

	if (out_tty < 0)
		out_tty = isatty(1);
	for (i = 0; i < len; i++) {
		out[outn++] = s[i];
		if (outn == sizeof(out) || (s[i] == '\n' && out_tty))
			fuzix_flush();
	}
	return len;
}
void mp_hal_stdout_tx_strn_cooked(const char *s, size_t len) { mp_hal_stdout_tx_strn(s, len); }
void mp_hal_stdout_tx_str(const char *s) { mp_hal_stdout_tx_strn(s, strlen(s)); }

static void err_print(void *env, const char *s, size_t len) { write(2, s, len); }
const mp_print_t mp_stderr_print = { NULL, err_print };

/* ---- The keyboard: each key at once for the prompt, as usual otherwise */
static struct termios usual;
static char have_usual, raw;
static int interrupt = -1;

void fuzix_tty(int on)
{
	struct termios t;

	if (on == raw && !on)
		return;
	if (!have_usual) {
		if (tcgetattr(0, &usual))
			return;
		have_usual = 1;
	}
	t = usual;
	if (on) {
		t.c_lflag &= ~(ICANON | ECHO);
		/* The prompt sees Ctrl-C as a key, a program is interrupted */
		if (interrupt == -1)
			t.c_lflag &= ~ISIG;
		t.c_iflag &= ~ICRNL;
		t.c_cc[VMIN] = 1;
		t.c_cc[VTIME] = 0;
	}
	tcsetattr(0, TCSADRAIN, &t);
	raw = on;
}

void mp_hal_set_interrupt_char(char c)
{
	interrupt = c == 3 ? 3 : -1;
	if (raw)
		fuzix_tty(interrupt == -1);
}

static void on_interrupt(int s)
{
	/* The kernel clears it with each signal */
	signal(SIGINT, on_interrupt);
	mp_sched_keyboard_interrupt();
}

static char last_end;		/* the input is over: end the line, then the program */

int mp_hal_stdin_rx_chr(void)
{
	unsigned char c;
	int n;

	fuzix_flush();
	if (isatty(0))
		fuzix_tty(1);
	for (;;) {
		n = read(0, &c, 1);
		if (n == 1) {
			last_end = 0;
			return c;
		}
		if (n == 0) {
			last_end = !last_end;
			return last_end ? '\r' : 4;
		}
		if (errno != EINTR)
			return 4;
		mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
	}
}

/* input(): on a keyboard with editing, from a file as it is */
int fuzix_input(vstr_t *line, const char *prompt)
{
	unsigned char c;
	int n;

	if (isatty(0)) {
		n = readline(line, prompt);
		fuzix_tty(0);
		return n;
	}
	fuzix_flush();
	for (;;) {
		n = read(0, &c, 1);
		if (n < 0 && errno == EINTR) {
			mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
			continue;
		}
		if (n <= 0)
			return line->len ? 0 : 4;
		if (c == '\n')
			return 0;
		vstr_add_char(line, c);
	}
}

/* ---- The clock */
static uint64_t micros(void)
{
	static char tenths;
	__ktime_t t;

	if (!tenths) {
		if (_time(&t, 2) == 0)
			return (uint64_t)t.high << 32 | (uint32_t)t.low;
		tenths = 1;		/* a kernel before 1.2 */
	}
	_time(&t, 1);
	return (uint64_t)(uint32_t)t.low * 100000;
}
mp_uint_t mp_hal_ticks_ms(void) { return micros() / 1000; }
mp_uint_t mp_hal_ticks_us(void) { return micros(); }
mp_uint_t mp_hal_ticks_cpu(void) { return micros(); }

/* The time of day is in whole seconds. The other clock gives the part of a second,
   which is right to a second, and exact from one call to the next. */
uint64_t mp_hal_time_ns(void)
{
	static uint64_t base;
	uint64_t up = micros(), now = (uint64_t)time(NULL) * 1000000;

	if (base + up < now || base + up >= now + 1000000)
		base = now - up;
	return (base + up) * 1000;
}

/* The kernel can wait for tenths of a second. What is left over is spent looking at
   the clock. Ctrl-C ends it. */
void mp_hal_delay_us(mp_uint_t us)
{
	uint64_t end = micros() + us;
	int64_t left;

	fuzix_flush();
	while ((left = end - micros()) > 0) {
		if (left > 110000)
			_pause(left > 1000000 ? 10 : (left - 10000) / 100000);
		mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
	}
}

void mp_hal_delay_ms(mp_uint_t ms)
{
	for (; ms > 1000000; ms -= 1000000)
		mp_hal_delay_us(1000000000);
	mp_hal_delay_us(ms * 1000);
}

unsigned long fuzix_seed(void)
{
	static unsigned n;

	return (unsigned long)micros() ^ (n += 0x9E3779B9) ^ (unsigned long)time(NULL) ^ (unsigned long)getpid() * 2654435761UL;
}

void fuzix_start(void)
{
	signal(SIGINT, on_interrupt);
	signal(SIGPIPE, SIG_IGN);
}

void fuzix_end(void)
{
	fuzix_flush();
	fuzix_tty(0);
}
