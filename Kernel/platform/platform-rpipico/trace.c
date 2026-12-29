/*
 * What programs do, for strace, and which files they have open, for lsof and
 * fuser. All of that is for root only. And the arguments and sizes for ps and top.
 *
 * strace names a process, and from then on each of its system calls leaves two
 * records here: when it goes in, and when it comes out. Its children too, if
 * asked. When there is no room the program waits for strace to read them, but not
 * for ever: strace may itself be waiting for that program (sshd, for example).
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stddef.h>
#include <hardware/regs/addressmap.h>
#include "globals.h"
#include "pico_ioctl.h"
#include "trace.h"

static ptptr find(uint16_t pid)
{
	ptptr p;

	for (p = ptab; p < ptab_end; p++)
		if (p->p_pid == pid && p->p_status != P_EMPTY && p->p_status != P_ZOMBIE)
			return p;
	return NULL;
}

#ifdef CONFIG_PROTECT
#define RECORDS	18

static struct trace_record ring[RECORDS];
static uint8_t first, used;		/* the oldest, and how many */
static uint16_t lost;
uint16_t tracer;			/* strace, 0 if there is none */
static uint8_t follow;
static uint16_t traced[PTABSIZE];	/* the process in this slot, 0 for no */


static void stop(void)
{
	tracer = 0;
	memset(traced, 0, sizeof(traced));
	used = 0;
	wakeup(&used);
}

/* A slot can have gone to another process: the number has to be the same */
static bool is_traced(ptptr p)
{
	unsigned i = p - ptab, up = p->p_pptr - ptab;

	if (traced[i] == p->p_pid)
		return true;
	if (!follow || p->p_pid == tracer || up >= PTABSIZE ||
		!traced[up] || traced[up] != ptab[up].p_pid)
		return false;
	traced[i] = p->p_pid;
	return true;
}

/* As much of it as fits and as there is */
static uint8_t copy(uint8_t *to, uint32_t from, uint32_t n)
{
	if (n > sizeof(ring[0].text))
		n = sizeof(ring[0].text);
	n = valaddr_r((const uint8_t *)from, n);
	memcpy(to, (void *)from, n);
	return n;
}

/* Text up to and with its 0, if that fits */
static uint8_t copy_text(uint8_t *to, uint32_t from, uint8_t room)
{
	uint8_t n = valaddr_r((const uint8_t *)from, room), i;

	for (i = 0; i < n; i++)
		if ((to[i] = ((const uint8_t *)from)[i]) == 0)
			return i + 1;
	return i;
}

/* In one or two tenths of a second, if nobody does it before */
static void wake_me_soon(void)
{
	di();
	udata.u_ptab->p_timeout = 3;
	ptimer_insert();
}

/* The next record, or NULL if it has to do without */
static struct trace_record *next(uint8_t kind)
{
	uint32_t start = (uint32_t)time_us_64();
	struct trace_record *r;

	while (used == RECORDS) {
		if (!find(tracer)) {
			stop();
			return NULL;
		}
		if ((uint32_t)time_us_64() - start > 1000000 || udata.u_cursig) {
			lost++;
			return NULL;
		}
		wakeup(&ring);
		wake_me_soon();
		psleep(&used);
		udata.u_ptab->p_timeout = 0;
		ei();
	}
	if (!tracer)
		return NULL;
	r = &ring[(first + used++) % RECORDS];
	memset(r, 0, sizeof(*r));
	r->kind = kind;
	r->pid = udata.u_ptab->p_pid;
	r->call = udata.u_callno;
	r->time = (uint32_t)time_us_64();
	/* Not for each: to change over takes long */
	if (used == RECORDS / 2)
		wakeup(&ring);
	return r;
}

/* The calls that begin with one name, and with two */
static const uint8_t with_name[] = {
	1, 4, 6, 10, 12, 13, 14, 15, 22, 23, 34, 43, 46, 51, 52, 63 };
static const uint8_t with_two[] = { 3, 5, 33 };
#define CALL_READ	7
#define CALL_WRITE	8
#define CALL_LSEEK	9
#define CALL_PIPE	40
#define CALL_WAITPID	55

void trace_enter(void)
{
	struct trace_record *r;
	uint8_t i;

	if (!is_traced(udata.u_ptab) || !(r = next(TRACE_ENTER)))
		return;
	r->arg[0] = udata.u_argn;
	r->arg[1] = udata.u_argn1;
	r->arg[2] = udata.u_argn2;
	r->arg[3] = udata.u_argn3;
	for (i = 0; i < sizeof(with_name); i++)
		if (with_name[i] == r->call)
			r->length = copy_text(r->text, r->arg[0], sizeof(r->text));
	for (i = 0; i < sizeof(with_two); i++)
		if (with_two[i] == r->call) {
			r->length = copy_text(r->text, r->arg[0], sizeof(r->text) / 2);
			r->length += copy_text(r->text + r->length, r->arg[1],
				sizeof(r->text) - r->length);
		}
	if (r->call == CALL_WRITE)
		r->length = copy(r->text, r->arg[1], r->arg[2]);
	if (r->call == CALL_LSEEK)
		r->length = copy(r->text, r->arg[1], 4);
}

void trace_leave(void)
{
	struct trace_record *r;

	if (!is_traced(udata.u_ptab) || !(r = next(TRACE_LEAVE)))
		return;
	r->arg[0] = udata.u_retval;
	r->arg[1] = udata.u_error;
	if (udata.u_error)
		return;
	if (r->call == CALL_READ)
		r->length = copy(r->text, udata.u_argn1, udata.u_retval);
	if (r->call == CALL_LSEEK)
		r->length = copy(r->text, udata.u_argn1, 4);
	if (r->call == CALL_PIPE)
		r->length = copy(r->text, udata.u_argn, 8);
	if (r->call == CALL_WAITPID && udata.u_argn1)
		r->length = copy(r->text, udata.u_argn1, 4);
}

void trace_signal(uint8_t sig)
{
	struct trace_record *r;

	if (!is_traced(udata.u_ptab) || !(r = next(TRACE_SIGNAL)))
		return;
	r->arg[0] = sig;
}

/* strace waits for the next ones. None: all that it follows have ended */
static int trace_read(char *data)
{
	uint8_t i, n = 0;

	if (tracer != udata.u_ptab->p_pid) {
		udata.u_error = ESRCH;
		return -1;
	}
	while (!used) {
		for (i = 0; i < PTABSIZE; i++)
			if (traced[i] && find(traced[i]) == ptab + i)
				break;
		if (i == PTABSIZE)
			return 0;
		wake_me_soon();
		if (psleep_flags(&ring, 0))
			return -1;
		udata.u_ptab->p_timeout = 0;
		ei();
	}
	while (used && n < TRACE_MOST) {
		if (n == 0)
			ring[first].lost = lost, lost = 0;
		if (uput(&ring[first], data, sizeof(ring[0])))
			return -1;
		data += sizeof(ring[0]);
		first = (first + 1) % RECORDS;
		used--;
		n++;
	}
	wakeup(&used);
	return n;
}

static int trace_start(char *data)
{
	struct trace_start t;
	ptptr p;

	if (uget(data, &t, sizeof(t)))
		return -1;
	if (tracer && !find(tracer))
		stop();
	if (t.pid == 0) {	/* the end */
		if (tracer == udata.u_ptab->p_pid)
			stop();
		return 0;
	}
	/* strace itself, for another one, or the program that it has started */
	if (t.tracer != udata.u_ptab->p_pid && t.tracer != udata.u_ptab->p_pptr->p_pid) {
		udata.u_error = EINVAL;
		return -1;
	}
	if (tracer && tracer != t.tracer) {
		udata.u_error = EBUSY;
		return -1;
	}
	p = find(t.pid);
	if (!p || t.pid == t.tracer) {
		udata.u_error = ESRCH;
		return -1;
	}
	if (!tracer)
		first = used = lost = 0;
	tracer = t.tracer;
	follow = t.follow;
	traced[p - ptab] = t.pid;
	return 0;
}
#else
static int trace_read(char *data)
{
	used(data);
	udata.u_error = ENODEV;
	return -1;
}
#define trace_start trace_read
#endif

/* The next open file, or directory that a process is in, from index on */
static int open_line(char *data)
{
	struct open_line l;
	uint32_t part[(sizeof(udata.u_files) + 8) / 4];
	inoptr ino;
	oft *o;
	uint8_t n;

	if (uget(data, &l, sizeof(l)))
		return -1;
	for (; l.index / 32 < PTABSIZE; l.index++) {
		ptptr p = ptab + l.index / 32;
		int what = l.index % 32;

		if (p->p_status == P_EMPTY || p->p_status == P_ZOMBIE || what > UFTSIZE) {
			l.index |= 31;
			continue;
		}
		o = NULL;
		if (what == 0) {
			if (peek_udata(p, offsetof(struct u_data, u_cwd), part, 4))
				continue;
			ino = (inoptr)part[0];
		} else {
			uint32_t at = offsetof(struct u_data, u_files) + what - 1;
			if (peek_udata(p, at & ~3UL, part, 4))
				continue;
			n = ((uint8_t *)part)[at & 3];
			if (n >= OFTSIZE)
				continue;
			o = of_tab + n;
			ino = o->o_inode;
		}
		if (ino < i_tab || ino >= i_tab + ITABSIZE)
			continue;
		l.pid = p->p_pid;
		l.uid = p->p_uid;
		memcpy(l.name, p->p_name, sizeof(l.name));
		l.file = what - 1;
		l.access = o ? o->o_access : 0;
		l.place = o ? o->o_ptr : 0;
		l.shared = o ? o->o_refs : 0;
		l.dev = ino->c_dev;
		l.ino = ino->c_num;
		l.mode = ino->c_node.i_mode;
		l.rdev = ino->c_node.i_addr[0];
		l.size = ino->c_node.i_size;
		return uput(&l, data, sizeof(l));
	}
	udata.u_error = ENOENT;
	return -1;
}

/* A word of the program's own memory, by its address there */
static bool own_word(ptptr p, uint32_t address, uint32_t *to)
{
	uint32_t at = address - PROGBASE;

	return !(at & 3) && at >= UDATA_SIZE && at < p->p_top - PROGBASE &&
		peek_udata(p, at, to, 4) == 0;
}

/* The program can have written over its arguments and the pointers to them, so nothing
 * that comes from there is trusted */
int process_line(char *data)
{
	struct process_line l;
	uint32_t sp, count, at, word;
	ptptr p;

	if (uget(data, &l.pid, sizeof(l.pid)))
		return -1;
	memset(&l.data, 0, sizeof(l) - offsetof(struct process_line, data));
	if (l.pid == 0) {
		l.data = (SRAM_END - SRAM_BASE) / 1024 - procmem;
		return uput(&l, data, sizeof(l));
	}
	p = find(l.pid);
	if (!p) {
		udata.u_error = ESRCH;
		return -1;
	}
	if (peek_udata(p, offsetof(struct u_data, u_break), &at, 4) == 0 &&
		at - PROGLOAD < PROGTOP - PROGLOAD)
		l.data = (at - PROGLOAD + 1023) / 1024;

	/* The stack begins with how many there are and the address of their list. The
	   list begins with the address of the first text, and the others follow that */
	if ((udata.u_euid == 0 || udata.u_ptab->p_uid == p->p_uid) &&
		peek_udata(p, offsetof(struct u_data, u_isp), &sp, 4) == 0 &&
		own_word(p, sp, &count) && own_word(p, sp + 4, &at) &&
		own_word(p, at, &at) && own_word(p, at & ~3UL, &word))
		while (count && l.length < sizeof(l.text)) {
			char c = ((char *)&word)[at++ & 3];

			l.text[l.length++] = c;
			if (c == 0)
				count--;
			if ((at & 3) == 0 && !own_word(p, at, &word))
				break;
		}
	return uput(&l, data, sizeof(l));
}

int trace_ioctl(uint16_t request, char *data)
{
	if (esuper())
		return -1;
	if (request == PICOIOC_OPEN_LINE)
		return open_line(data);
	if (request == PICOIOC_TRACE_START)
		return trace_start(data);
	return trace_read(data);
}
