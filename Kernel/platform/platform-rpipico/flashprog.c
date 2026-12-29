/*
 * Programs with their code in the flash, behind the kernel. That code never
 * changes, so it takes no memory, is not swapped and is not copied for a child.
 * Only the data is in memory.
 *
 * The file on the disk is still a complete program. In its header is a sum of
 * the file: if the flash has the same then it is used, and if not (another
 * version of the kernel or of the program) the program is loaded as always.
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <elf.h>
#include "globals.h"
#include "klog.h"
#include "flashprog.h"
#include "pico_ioctl.h"

#define DIR	((const struct flash_dir *)FLASH_PROGS)
#define PROG	((const struct flash_prog *)(DIR + 1))

_Static_assert(sizeof(struct flash_dir) == 20 && sizeof(struct flash_prog) == 52, "not as flashprogs.py has it");

static uint32_t flash_end = FLASH_PROGS;	/* nothing there */
static uint16_t starts[FLASH_PROGS_MAX];
static uint8_t fast[FLASH_PROGS_MAX];		/* these run from memory */
static uint16_t once[PTABSIZE];		/* and the next one of this process */

/* Told already that these are not in the flash */
static uint8_t missed[8][FLASH_ID_SIZE];
static uint8_t misses;

void flashprog_init(void)
{
	const uint32_t *p = (const uint32_t *)FLASH_PROGS;
	uint32_t i, sum = 0, size = DIR->size;

	if (DIR->magic != FLASH_DIR_MAGIC)
		return;
	if (DIR->progload != PROGLOAD || (size & 3) || size > FLASH_PROGS_END - FLASH_PROGS ||
	    DIR->count > FLASH_PROGS_MAX || size < sizeof(*DIR) + DIR->count * sizeof(*PROG)) {
		kputs("Programs in flash: for another kernel, not used\n");
		return;
	}
	for (i = 3; i < size / 4; i++)
		sum += p[i];
	if (sum != DIR->sum) {
		kputs("Programs in flash: damaged, not used\n");
		return;
	}
	flash_end = FLASH_PROGS + size;
	kprintf("%d programs in flash, %d kB\n", DIR->count, (size + 1023) / 1024);
}

/* How many bytes from here on can a program read? */
usize_t flashprog_room(uaddr_t a)
{
	return a >= FLASH_PROGS && a < flash_end ? flash_end - a : 0;
}

/* An address of code as it is in the program's file */
uaddr_t flashprog_in_file(uaddr_t a)
{
	uint32_t i;

	if (flashprog_room(a))
		for (i = 0; i < DIR->count; i++)
			if (a - PROG[i].text < PROG[i].text_size)
				return a - PROG[i].text;
	return a;
}

/* Is this file in the flash? */
static const struct flash_prog *find(const uint8_t *ident)
{
	const uint8_t *id = ident + FLASH_ID_AT;
	uint32_t i;

	for (i = 0; i < FLASH_ID_SIZE && !id[i]; i++);
	if (i == FLASH_ID_SIZE)
		return NULL;	/* it is not meant to be */
	if (flash_end != FLASH_PROGS)
		for (i = 0; i < DIR->count; i++)
			if (memcmp(id, PROG[i].id, FLASH_ID_SIZE) == 0)
				return PROG + i;
	return NULL;
}

/* Is it to run from there? Not if somebody wants it to be fast, and it fits */
const struct flash_prog *flashprog_find(const uint8_t *ident)
{
	const struct flash_prog *p = find(ident);
	uint16_t *pid = once + (udata.u_ptab - ptab);
	uint8_t now = *pid == udata.u_ptab->p_pid;

	*pid = 0;
	if (p && (now || fast[p - PROG]) &&
	    p->text_size + p->top + (FLASH_STACK(p) ? FLASH_STACK(p) : USERSTACK) + FAST_ROOM <= ramtop - PROGLOAD)
		return NULL;
	return p;
}

int flashprog_fast(char *data)
{
	struct fast_program f;
	uint32_t i;

	if (!data) {
		once[udata.u_ptab - ptab] = udata.u_ptab->p_pid;
		return 0;
	}
	if (uget(data, &f, sizeof(f)))
		return -1;
	if (f.what > FAST_ASK) {
		udata.u_error = EINVAL;
		return -1;
	}
	if (f.what != FAST_ASK && esuper())
		return -1;
	if (flash_end != FLASH_PROGS)
		for (i = 0; i < DIR->count; i++)
			if (strncmp(f.name, PROG[i].name, sizeof(f.name)) == 0) {
				if (f.what != FAST_ASK)
					fast[i] = f.what;
				return fast[i];
			}
	udata.u_error = ENOENT;
	return -1;
}

void flashprog_started(const struct flash_prog *p)
{
	uint16_t *n = starts + (p - PROG);

	if (*n != 0xffff)
		++*n;
}

/* For dmesg, once for each program */
void flashprog_missed(const uint8_t *ident, const char *name)
{
	const uint8_t *id = ident + FLASH_ID_AT;
	uint32_t i, any = 0;

	for (i = 0; i < FLASH_ID_SIZE; i++)
		any |= id[i];
	if (!any || misses == 8 || find(ident))
		return;
	for (i = 0; i < misses; i++)
		if (memcmp(id, missed[i], FLASH_ID_SIZE) == 0)
			return;
	memcpy(missed[misses++], id, FLASH_ID_SIZE);
	log_text(name, sizeof(udata.u_name));
	log_text(": another version than in the flash, runs from the card\n", 99);
}

int flashprog_line(char *data)
{
	struct flash_line l;

	if (uget(data, &l, sizeof(l)))
		return -1;
	if (flash_end == FLASH_PROGS || l.index >= DIR->count) {
		udata.u_error = ENOENT;
		return -1;
	}
	memcpy(l.name, PROG[l.index].name, sizeof(l.name));
	l.code = PROG[l.index].text_size;
	l.memory = PROG[l.index].top + (FLASH_STACK(PROG + l.index) ? FLASH_STACK(PROG + l.index) : USERSTACK);
	l.starts = starts[l.index];
	return uput(&l, data, sizeof(l));
}
