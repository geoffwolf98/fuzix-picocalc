/*
 *	Runs one FUZIX program, the file that goes in the image, on an emulated
 *	Cortex-M33. run.py puts the program and its input in memory. This is just
 *	enough of a kernel to read, write and get memory, and to use the files of
 *	the folder that run.py was started in.
 */
#include <stdint.h>

struct job {
	uint32_t entry, sp, brk, limit, inlen, stack_low, stack_limit, tty;
	char *from, *to;	/* files for the standard input and output, or 0 */
	char in[];
};
#define JOB ((struct job *)0x38080000)
#define BASE	0x38010000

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
static uint32_t drawn;
static void save_screen(void);
static void quit(char kind, uint32_t v)
{
	char b[14] = "\n@@", *p = b + 3;
	int i;
	if (drawn)
		save_screen();
	*p++ = kind;
	for (i = 28; i >= 0; i -= 4)
		*p++ = "0123456789abcdef"[v >> i & 15];
	*p++ = '\n';
	out(b, p - b);
	semi(0x18, (void *)0x20026);
	for (;;);
}

/* Files 3 to 10: the handle qemu gave plus 1, and the place in the file. The last
   two are the standard input and output, if those are files. */
static struct { uint32_t h, pos; } file[10];
static uint8_t moved[2];	/* the standard input or output is a file now, by dup2() */

static uint32_t length(const char *s)
{
	uint32_t n = 0;
	while (s[n])
		n++;
	return n;
}

/* Returns the error */
static uint32_t file_call(int call, uint32_t *f, uint32_t *r)
{
	uint32_t a[3], i, fd = f[0] - 3;
	int32_t *off;

	if (call == 1 || call == 6) {
		a[0] = f[0];
		a[1] = length((char *)f[0]);
		if (call == 6) {
			*r = semi(0x0E, a) ? -1 : 0;
			return *r ? 2 : 0;
		}
		for (i = 0; i < 8 && file[i].h; i++);
		if (i == 8)
			return 24;
		a[2] = a[1];
		a[1] = f[1] & 1024 ? 7 : f[1] & 3 ? 3 : 1;
		file[i].h = semi(1, a) + 1;
		if (!file[i].h && f[1] & 256) {
			a[1] = 7;
			file[i].h = semi(1, a) + 1;
		}
		if (!file[i].h)
			return 2;
		a[0] = file[i].h - 1;
		file[i].pos = f[1] & 4 ? semi(0x0C, a) : 0;	/* O_APPEND */
		*r = i + 3;
		return 0;
	}
	if (f[0] < 2)
		fd = 8 + f[0];
	if (fd >= 10 || !file[fd].h)
		return 9;
	a[0] = file[fd].h - 1;
	if (call == 2) {
		semi(2, a);
		file[fd].h = 0;
		*r = 0;
	} else if (call == 9) {
		off = (int32_t *)f[1];
		if (f[2] == 1)
			*off += file[fd].pos;
		else if (f[2] == 2)
			*off += semi(0x0C, a);
		if (*off < 0)
			return 22;
		file[fd].pos = *off;
		*r = 0;
	} else {
		a[1] = file[fd].pos;
		semi(0x0A, a);
		a[1] = f[1];
		a[2] = f[2];
		*r = f[2] - semi(call == 7 ? 6 : 5, a);
		file[fd].pos += *r;
	}
	return 0;
}

/* struct _uzistat. A folder has a length, but can not be read. */
static uint32_t stat_call(char *name, uint8_t *to)
{
	uint32_t a[3] = { (uint32_t)name, 1, length(name) }, h, i, n;

	h = semi(1, a);
	if (h == -1)
		return 2;
	for (i = 0; i < 32; i++)
		to[i] = 0;
	n = semi(0x0C, &h);
	a[0] = h;
	a[1] = (uint32_t)to;
	a[2] = 1;
	i = n && semi(6, a);	/* can not be read */
	*(uint16_t *)(to + 4) = i ? 040755 : 0100644;
	*(uint32_t *)(to + 16) = n;
	semi(2, &h);
	return 0;
}

/* With --tty: a screen of 40 by 26, and a keyboard read with VMIN 0 and VTIME 1.
   A 0 in the input is half a second without a key. Two seconds after the last one
   the program is stopped, if it did not end. */
static uint32_t nowait, poll, quiet, no_room, taken;

static int32_t keyboard(char *to, uint32_t size)
{
	uint32_t start = semi(0x10, 0), n = 0, now;

	for (;;) {
		now = semi(0x10, 0);
		if (now >= quiet) {
			if (inpos == JOB->inlen) {
				if (quiet && now > quiet + 200)
					quit('x', 99);
				if (!quiet)
					quiet = now;
			} else if (!JOB->in[inpos]) {
				inpos++;
				quiet = now + 50;
			} else {
				while (n < size && inpos < JOB->inlen && JOB->in[inpos] && n < 3)
					to[n++] = JOB->in[inpos++];
				if (inpos == JOB->inlen)
					quiet = now;
				return n;
			}
		}
		if (nowait)
			return -1;
		if (poll)
			return 0;
		if (now - start >= 10)
			return 0;
	}
}

/* The picture on the display, for a program that draws. It is in screen.ppm at the end */
#define FB ((uint8_t *)0x80000000)
static uint32_t text_since = 1;
struct picture {
	uint16_t x, y, w, h, stride;
	uint8_t bits, spare;
	const uint8_t *pixels, *palette;
	const uint16_t *rows;
};

static uint32_t draw(const struct picture *p)
{
	uint32_t x, y, i, was = text_since;

	if (!p)
		return 0;
	if (was)
		for (i = 0; i < 320 * 320 * 3; i++)
			FB[i] = 0;
	text_since = 0;
	drawn = 1;
	for (y = 0; y < p->h; y++)
		for (x = p->rows[2 * y]; x < p->rows[2 * y + 1] && x < p->w; x++) {
			uint8_t c = p->pixels[y * p->stride + x / 2];
			c = x & 1 ? c & 15 : c >> 4;
			for (i = 0; i < 3; i++)
				FB[((p->y + y) * 320 + p->x + x) * 3 + i] = p->palette[c * 3 + i];
		}
	return was ? 2 : 0;
}

static void save_screen(void)
{
	static const char name[] = "screen.ppm", head[] = "P6 320 320 255\n";
	uint32_t a[3] = { (uint32_t)name, 5, 10 }, h = semi(1, a);

	a[0] = h; a[1] = (uint32_t)head; a[2] = 15;
	semi(5, a);
	a[0] = h; a[1] = (uint32_t)FB; a[2] = 320 * 320 * 3;
	semi(5, a);
	semi(2, &h);
}

void svc_c(uint32_t *f)
{
	int call = *(uint8_t *)(f[6] - 2);
	uint32_t r = -1, e = 0, n;
	char *to;
	static uint32_t begun;
	uint32_t a[3];

	if (!begun++) {
		for (n = 0; n < 2; n++) {
			a[0] = (uint32_t)(n ? JOB->to : JOB->from);
			a[1] = n ? 7 : 1;
			if (a[0]) {
				a[2] = length((char *)a[0]);
				file[8 + n].h = semi(1, a) + 1;
			}
		}
	}
	switch (call) {
	case 0:	/* _exit. How much of the stack was never used? */
		for (n = JOB->stack_low; n < JOB->sp && *(uint8_t *)n == 0xA5; n++);
		quit('x', (n - JOB->stack_low) << 8 | (f[0] & 255));
	case 7:	/* read */
		if (f[0] != 0 || JOB->from || moved[0]) { e = file_call(call, f, &r); break; }
		to = (char *)f[1];
		if (JOB->tty) {
			r = keyboard(to, f[2]);
			e = r == -1 ? 11 : 0;
			break;
		}
		/* Not more than 1000 at a time, as from a pipe */
		for (n = 0; n < f[2] && n < 1000 && inpos < JOB->inlen; n++)
			*to++ = JOB->in[inpos++];
		r = n;
		break;
	case 8:	/* write */
		if (f[0] != 2 && (f[0] != 1 || JOB->to || moved[1])) { e = file_call(call, f, &r); break; }
		/* The screen is the same open file as the keyboard. If that does not wait,
		   only so much goes out, as over ssh */
		if (nowait && no_room) { no_room = 0; e = 11; break; }
		r = nowait && f[2] > 100 ? 100 : f[2];
		no_room = r < f[2];
		out((char *)f[1], r);
		if (JOB->tty != 2)
			text_since = 1;
		break;
	case 30: /* brk */
	case 31: /* sbrk */
		n = call == 30 ? f[0] : JOB->brk + f[0];
		if (n > JOB->limit) { e = 12; break; }
		r = call == 30 ? 0 : JOB->brk;
		/* The kernel gives it empty */
		for (uint32_t z = JOB->brk; z < n; z++)
			*(char *)z = 0;
		JOB->brk = n;
		break;
	case 36: /* dup2: a file for the standard input or output. It is closed as well then */
		if (f[1] > 1 || f[0] < 3 || f[0] > 10) { e = 9; break; }
		file[8 + f[1]] = file[f[0] - 3];
		file[f[0] - 3].h = 0;
		moved[f[1]] = 1;
		r = f[1];
		break;
	case 2: /* close */
		if (f[0] < 3 || f[0] == 11) { r = 0; break; }
		if (f[0] < 11 && !file[f[0] - 3].h) { r = 0; break; }	/* gone by dup2() */
	case 1: /* open */
		if (call == 1 && JOB->tty == 2 && *(uint32_t *)f[0] == 0x7665642F) { r = 11; break; }	/* /dev... */
	case 6: /* unlink */
	case 9: /* lseek */
		e = file_call(call, f, &r);
		break;
	case 15: /* stat: a file with a size, or nothing */
		e = stat_call((char *)f[0], (uint8_t *)f[1]);
		r = e ? -1 : 0;
		break;
	case 18: /* getpid */
		r = 5;
		break;
	case 27: /* time: tenths of a second or microseconds that this has been running */
		((uint32_t *)f[0])[0] = f[1] == 2 ? semi(0x10, 0) * 10000 : semi(0x10, 0) / 10;
		((uint32_t *)f[0])[1] = 0;
		r = 0;
		break;
	case 29: /* ioctl */
		/* 2: over ssh, and file 11 is the display of the PicoCalc */
		if (!JOB->tty || (f[0] > 2 && f[0] != 11) || (JOB->tty == 2 && f[0] < 3 && f[1] == 0x0F44)) { e = 25; break; }
		if (f[1] == 10) {
			((uint16_t *)f[2])[0] = 26;
			((uint16_t *)f[2])[1] = 40;
		}
		if (f[1] >= 2 && f[1] <= 4)	/* c_cc[VMIN] and [VTIME] */
			poll = !((uint8_t *)f[2])[8] && !((uint8_t *)f[2])[9];
		r = f[1] == 0x0F44 ? draw((void *)f[2]) : 0;
		if (f[1] == 0x0F45) {	/* the sounds are told in the output */
			static uint32_t notes;
			uint8_t *a = (uint8_t *)f[2];
			char b[3] = "00 ";
			if (a[0] == 1 && ++notes % 7 == 0) { e = 11; r = -1; break; }
			if (a[0] == 0 && !notes) break;
			if (a[0] == 3) r = 5;
			out("{", 1);
			for (n = 0; n < (a[0] == 1 ? 6 : a[0] == 2 ? 15 : a[0] == 3 ? 2 : 1); n++) {
				b[0] = "0123456789abcdef"[a[n] >> 4]; b[1] = "0123456789abcdef"[a[n] & 15];
				out(b, 3);
			}
			out("}", 1);
		}
		break;
	case 39: /* kill: a signal to itself that it does not take is the end */
		if (f[0] != 5) { e = 3; break; }
		if (f[1] && f[1] < 32 && !(taken & 1UL << f[1]))
			quit('x', 128 + f[1]);
		r = 0;
		break;
	case 47: /* fcntl */
		if (f[0] == 0 && f[1] == 1)
			nowait = f[2] & 16;
		r = 0;
		break;
	case 35: /* signal */
		if (f[0] && f[0] < 32)
			taken = f[1] ? taken | 1UL << f[0] : taken & ~(1UL << f[0]);
	case 37: /* pause */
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
	/* What it wanted to touch, if that is what was wrong */
	uint32_t why = *(volatile uint32_t *)0xE000ED28;
	if (why & 0x80) {
		static const char at[] = "\n[not its memory: ";
		char b[10]; int i;
		uint32_t v = *(volatile uint32_t *)0xE000ED34;
		for (i = 0; i < 8; i++) b[i] = "0123456789abcdef"[v >> (28 - 4 * i) & 15];
		b[8] = ']';
		out(at, sizeof(at) - 1); out(b, 9);
	}
	quit('f', (uint32_t)f >= BASE && (uint32_t)f < JOB->limit ? f[6] : 0);
}

/* As protect.c in the kernel: a program has only its own memory, in blocks of 4 kB,
   and can read the flash. */
#define MPU(n)	(((volatile uint32_t *)0xE000ED90)[n])

static void room(void)
{
	uint32_t from = BASE - 1536, top = from + ((JOB->brk - from + 4095) & ~4095);

	if (top > JOB->limit)
		top = JOB->limit;
	MPU(4) = ((top - 1) & ~31) | 1;		/* RLAR */
	asm volatile("dsb\nisb");
}

void svc_all(uint32_t *f)
{
	svc_c(f);
	room();
}

void protect(void)
{
	MPU(12) = 0xFF;				/* MAIR0 */
	MPU(2) = 1;				/* RNR */
	MPU(3) = 0x10000000 | 3 << 1;		/* RBAR: read only */
	MPU(4) = (0x103FFFE0 & ~31) | 1;
	MPU(2) = 0;
	MPU(3) = BASE | 1 << 1;
	room();
	MPU(1) = 5;				/* on, all else only with rights */
	asm volatile("dsb\nisb");
}

asm(".thumb\n.syntax unified\n"
".thumb_func\nsvc: mrs r0, psp\n push {r4, lr}\n bl svc_all\n pop {r4, pc}\n"
".thumb_func\nfault: mrs r0, psp\n b fault_c\n"
".thumb_func\n.globl start\nstart: ldr r0, =0x38080000\n ldr r1, [r0]\n ldr r2, [r0, #4]\n"
" push {r0, r1}\n bl protect\n pop {r0, r1}\n ldr r2, [r0, #24]\n msr psplim, r2\n ldr r2, [r0, #4]\n msr psp, r2\n movs r3, #3\n msr control, r3\n isb\n bx r1\n");

__attribute__((section(".vectors"), used)) void *const vectors[16] = {
	__StackTop, start, fault, fault, fault, fault, fault, fault, 0, 0, 0, svc
};
