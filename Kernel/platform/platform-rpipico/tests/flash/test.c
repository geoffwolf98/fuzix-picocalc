/*
 * The kernel's own loader (syscall_execelf32.c), flashprog.c and check of
 * addresses on an emulated Cortex-M33. run.py gives it a program file and what
 * is in the flash.
 */
#include <kernel.h>
#include <kdata.h>
#include <elf.h>
#include "../../globals.h"
#include "../../flashprog.h"
#include "../../pico_ioctl.h"

#define FILE_SIZE	(*(volatile uint32_t *)0x38180000)
#define FILE_DATA	((uint8_t *)0x38180004)

uint8_t progbase[USERMEM] __attribute__((aligned(8)));
uaddr_t ramtop = (uaddr_t)PROGTOP;
struct p_tab ptab[PTABSIZE];
struct mount fs_tab[NMOUNTS];
static struct cinode node;
static uint8_t bufs[4][1024];
static int used_bufs, runs;
static uint32_t took;

static uint32_t semi(int op, const void *arg)
{
	register int r0 asm("r0") = op;
	register const void *r1 asm("r1") = arg;
	asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
	return r0;
}
static void put(const char *s) { semi(4, s); }
static void num(const char *n, uint32_t v)
{
	char b[12]; int i = 11; b[i] = 0;
	do b[--i] = '0' + v % 10; while (v /= 10);
	put(n); put(b + i); put("\n");
}
static void quit(void) { semi(0x18, (void *)0x20026); for (;;); }

void kputs(const char *s) { put(s); }
void kprintf(const char *f, ...) { put(f); }
void log_text(const char *p, int max) { char b[2] = ""; while (max-- && *p) { b[0] = *p++; put(b); } }
inoptr n_open(uint8_t *n, inoptr *p) { node.c_node.i_mode = F_REG | 0755; node.c_node.i_size = FILE_SIZE; return &node; }
uint8_t getperm(inoptr i) { return 7; }
void setftime(inoptr i, uint_fast8_t f) { }
void i_deref(inoptr i) { }
int16_t doclose(uint_fast8_t f) { return 0; }
void *tmpbuf(void) { return bufs[used_bufs++]; }
void tmpfree(void *p) { used_bufs--; }
void ssig(ptptr p, uint_fast8_t s) { put("killed\n"); quit(); }
void readi(inoptr i, uint_fast8_t f)
{
	uint32_t n = udata.u_count;
	if (udata.u_offset + n > FILE_SIZE)
		n = FILE_SIZE - udata.u_offset;
	memcpy(udata.u_base, FILE_DATA + udata.u_offset, n);
	udata.u_done = n;
	took += n;
}
int pagemap_realloc(struct exec *a, usize_t size)
{
	num("memory ", size);
	udata.u_ptab->p_top = PROGLOAD + size;
	return 0;
}
#include "valaddr.inc"

static void go(void);
static void again(void)
{
	udata.u_insys = 1;
	if (++runs < 3)
		go();
	else {
		struct flash_line l = { 0 };
		static uint8_t text[8];
		l.index = 0;
		/* The kernel's address checks */
		num("read flash ", valaddr_r((void *)FLASH_PROGS, 16));
		num("write flash ", valaddr_w((void *)FLASH_PROGS, 16));
		num("read kernel ", valaddr_r((void *)0x10000000, 16));
		num("read past the end ", valaddr_r((void *)(FLASH_PROGS + *(uint32_t *)(FLASH_PROGS + 4) - 4), 512));
		udata.u_ptab->p_top = PROGTOP;
		if (flashprog_line((char *)memcpy((void *)PROGLOAD, &l, sizeof(l))) == 0) {
			struct flash_line *r = (void *)PROGLOAD;
			num(r->name, r->starts);
		}
		quit();
	}
}
extern char __StackTop[];
void svc_c(uint32_t *f)
{
	int call = *(uint8_t *)(f[6] - 2);
	uint32_t i, r = 0, e = 0;
	switch (call) {
	case 0:
		num("exit ", f[0]);
		f[6] = (uint32_t)again & ~1;		/* on the program's stack, but good enough */
		return;
	case 8:
		if (valaddr_r((void *)f[1], f[2]) != f[2]) { r = -1; e = 14; break; }
		for (i = 0; i < f[2]; i++)
			semi(3, (char *)f[1] + i);
		r = f[2];
		break;
	case 30: udata.u_break = f[0]; udata.u_ptab->p_top = f[0]; break;
	case 31: r = udata.u_break; udata.u_break += f[0]; udata.u_ptab->p_top = udata.u_break; break;
	case 29: r = -1; e = 25; break;
	default: r = -1; e = 38;
	}
	f[0] = r; f[1] = e;
}
void fault_c(uint32_t *f) { num("crashed ", f[6]); num("cfsr ", *(uint32_t *)0xE000ED28); num("bfar ", *(uint32_t *)0xE000ED38); num("r0 ", f[0]); num("r3 ", f[3]); num("psr ", f[7]); num("word ", *(uint32_t *)f[6]); quit(); }

/* In the memory of the program that asks */
struct args { char *arg[3], *env[2], text[16]; };
extern arg_t _execve(void);
static uint8_t kstack[4096];
static void go2(void)
{
	took = 0;
	/* What another program left */
	memset((void *)PROGLOAD, 0xA5, 100000);
	struct args *a = (void *)PROGLOAD;
	memcpy(a->text, "hello\0last\0A=1", 15);
	a->arg[0] = a->text; a->arg[1] = a->text + 6; a->arg[2] = 0;
	a->env[0] = a->text + 11; a->env[1] = 0;
	udata.u_ptab->p_top = PROGTOP;
	udata.u_argn = (arg_t)a->text; udata.u_argn1 = (arg_t)a->arg; udata.u_argn2 = (arg_t)a->env;
	_execve();
	num("no exec, error ", udata.u_error);
	quit();
}
static void go(void) { asm volatile("mov sp, %0\nbx %1" :: "r"(kstack + 4096), "r"(go2)); }

/* What _execve() ends with, but it says what was read first */
void doexec(uaddr_t entry)
{
	num("from the card ", took);
	udata.u_insys = 0;
	asm volatile("mov sp, %0\nbx %1" :: "r"(udata.u_sp), "r"(entry));
	__builtin_unreachable();
}

static void main_(void)
{
	udata.u_ptab = ptab;
	flashprog_init();
	go();
}
asm(".thumb\n.syntax unified\n"
".thumb_func\nsvc: mrs r0, psp\n push {r4, lr}\n bl svc_c\n pop {r4, pc}\n"
".thumb_func\nfault: mrs r0, psp\n b fault_c\n");
extern void svc(void), fault(void);
static void start(void)
{
	asm volatile("msr psp, %0\nmsr control, %1\nisb\nbx %2" :: "r"(kstack + 4096), "r"(2), "r"(main_));
}
__attribute__((section(".vectors"), used)) void *const vectors[16] = {
	__StackTop, start, fault, fault, fault, fault, fault, fault, 0, 0, 0, svc
};
