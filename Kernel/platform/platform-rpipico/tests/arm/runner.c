/*
 *	Runs one FUZIX program, the file that goes in the image, on an emulated
 *	Cortex-M33. run.py puts the program and its input in memory. This is just
 *	enough of a kernel to read, write and get memory.
 */
#include <stdint.h>

struct job {
	uint32_t entry, sp, brk, limit, inlen, stack_low;
	char in[];
};
#define JOB ((struct job *)0x38040000)

extern char __StackTop[];
extern void start(void);
void svc(void);
void fault(uint32_t *f);
static uint32_t inpos;

static uint32_t semi(int op, const void *arg)
{
	register int r0 asm("r0") = op;
	register const void *r1 asm("r1") = arg;
	asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
	return r0;
}

static void out(const char *s, uint32_t n)
{
	for (; n--; s++)
		semi(3, s);
}

/* The result goes after the output, for run.py to take off */
static void quit(char kind, uint32_t v)
{
	char b[14] = "\n@@", *p = b + 3;
	int i;
	*p++ = kind;
	for (i = 28; i >= 0; i -= 4)
		*p++ = "0123456789abcdef"[v >> i & 15];
	*p++ = '\n';
	out(b, p - b);
	semi(0x18, (void *)0x20026);
	for (;;);
}

void svc_c(uint32_t *f)
{
	int call = *(uint8_t *)(f[6] - 2);
	uint32_t r = -1, e = 0, n;
	char *to;

	switch (call) {
	case 0:	/* _exit. How much of the stack was never used? */
		for (n = JOB->stack_low; n < JOB->sp && *(uint8_t *)n == 0xA5; n++);
		quit('x', (n - JOB->stack_low) << 8 | (f[0] & 255));
	case 7:	/* read */
		if (f[0] != 0) { e = 9; break; }
		to = (char *)f[1];
		for (n = 0; n < f[2] && inpos < JOB->inlen; n++)
			*to++ = JOB->in[inpos++];
		r = n;
		break;
	case 8:	/* write */
		if (f[0] != 1 && f[0] != 2) { e = 9; break; }
		out((char *)f[1], f[2]);
		r = f[2];
		break;
	case 30: /* brk */
	case 31: /* sbrk */
		n = call == 30 ? f[0] : JOB->brk + f[0];
		if (n > JOB->limit) { e = 12; break; }
		r = call == 30 ? 0 : JOB->brk;
		JOB->brk = n;
		break;
	case 2: /* close */
		r = 0;
		break;
	default:
		e = 38;
	}
	f[0] = r;
	f[1] = e;
}

void fault_c(uint32_t *f)
{
	quit('f', f[6]);
}

asm(".thumb\n.syntax unified\n"
".thumb_func\nsvc: mrs r0, psp\n push {r4, lr}\n bl svc_c\n pop {r4, pc}\n"
".thumb_func\nfault: mrs r0, psp\n b fault_c\n"
".thumb_func\n.globl start\nstart: ldr r0, =0x38040000\n ldr r1, [r0]\n ldr r2, [r0, #4]\n"
" msr psp, r2\n movs r3, #2\n msr control, r3\n isb\n bx r1\n");

__attribute__((section(".vectors"), used)) void *const vectors[16] = {
	__StackTop, start, fault, fault, fault, fault, fault, fault, 0, 0, 0, svc
};
