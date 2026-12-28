#include <kernel.h>
#include <version.h>
#include <kdata.h>
#include <printf.h>
#include <exec.h>
#include <elf.h>

#undef DEBUG

#ifdef CONFIG_FLASH_PROGRAMS
#include "globals.h"
#include "flashprog.h"
#endif

/* This is a simple relocatable ELF loader. It requires -pie -static files with
 * a DYNAMIC program header. The dynamic relocation data is loaded into memory
 * and must be immediately after the bss (it's used to determine the location
 * of brk). For simplicity, it assumes that user mode memory can be directly
 * accessed. It also does very little validation of the ELF file as there's no
 * point on such systems.
 *
 * There are almost certainly incorrect assumptions in here because ELF is
 * awful. Use at your own risk.
 */

static void close_on_exec(void)
{
	/* Keep the mask separate to stop SDCC generating crap code */
	uint16_t m = 1U << (UFTSIZE - 1);
	int8_t j;

	for (j = UFTSIZE - 1; j >= 0; --j) {
		if (udata.u_cloexec & m)
			doclose(j);
		m >>= 1;
	}
	udata.u_cloexec = 0;
}

/* The arguments wait in as many buffers as they need, at most ARG_BUFS. The program
 * gets a larger stack when they are long. Nobody sleeps while holding them, so there
 * is one such set at a time. */

#define ARG_BUFS 8
#define ARGS_ON_STACK 1024	/* these fit in USERSTACK, as they always did */

struct arg_bufs {
	uint_fast16_t argc;
	uint_fast16_t len;		/* of the strings, with their ends */
	uint8_t *buf[ARG_BUFS];
};

static bool args_read(uint8_t **from, struct arg_bufs *a)
{
	uint8_t *p;
	uint8_t c;

	while ((p = (uint8_t *) ugetp(from++)) != NULL) {
		a->argc++;
		do {
			uint_fast16_t at = a->len & (BLKSIZE - 1);
			uint_fast8_t n = a->len >> BLKSHIFT;

			if (n == ARG_BUFS) {
				udata.u_error = E2BIG;
				return true;
			}
			if (at == 0)
				a->buf[n] = tmpbuf();
			c = ugetc(p++);
			a->buf[n][at] = c;
			a->len++;
		} while (c);
	}
	return false;
}

static uaddr_t args_extra(struct arg_bufs *a)
{
	uaddr_t n = (a->argc + 1) * sizeof(uptr_t) + ALIGNUP(a->len);

	return n > ARGS_ON_STACK ? n - ARGS_ON_STACK : 0;
}

/* The strings go below top, and the pointers to them below that */
static uint8_t **args_write(uint8_t *top, struct arg_bufs *a, int *argc)
{
	uint8_t *str = top - ALIGNUP(a->len);
	uint8_t **vec = (uint8_t **) str - (a->argc + 1);
	uint8_t **v = vec;
	bool start = true;

	for (uint_fast16_t i = 0; i < a->len; i += BLKSIZE)
		uput(a->buf[i >> BLKSHIFT], str + i, min(a->len - i, BLKSIZE));
	for (uint_fast16_t i = 0; i < a->len; i++) {
		if (start)
			uputp((uptr_t) (str + i), v++);
		start = !a->buf[i >> BLKSHIFT][i & (BLKSIZE - 1)];
	}
	uputp(0, v);
	*argc = a->argc;
	return vec;
}

static void args_free(struct arg_bufs *a)
{
	for (int i = 0; i < ARG_BUFS && a->buf[i]; i++)
		tmpfree(a->buf[i]);
}

/* User's execve() call. All other flavors are library routines. */
/*******************************************
execve (name, argv, envp)        Function 23
char *name;
char *argv[];
char *envp[];
********************************************/
#define name (uint8_t *)udata.u_argn
#define argv (uint8_t **)udata.u_argn1
#define envp (uint8_t **)udata.u_argn2

arg_t _execve(void)
{
	/* We aren't re-entrant where this matters */
	inoptr ino;
	Elf32_Ehdr ehdr;
	Elf32_Phdr* phdr = NULL;
#ifdef CONFIG_FLASH_PROGRAMS
	const struct flash_prog* fp;
#endif
	Elf32_Sym* symtab;
	struct arg_bufs args = { 0 };
	struct s_argblk* ebuf = NULL;
	uaddr_t dynamic;
	uaddr_t lomem;
	uaddr_t himem;
	uaddr_t stack = 0;	/* what the file asks for, 0 if it says nothing */
	uint_fast8_t mflags;

	himem = ramtop - PROGLOAD;

#ifdef DEBUG
	kprintf("_execve(%s)\n", name);
#endif

	if (!(ino = n_open_lock(name, NULLINOPTR))) {
		#ifdef DEBUG
			kprintf("failed: file not found\n");
		#endif
		return (-1);
	}

	if (!((getperm(ino) & OTH_EX) &&
	      (ino->c_node.i_mode & F_REG) &&
	      (ino->c_node.i_mode & (OWN_EX | OTH_EX | GRP_EX)))) {
#ifdef DEBUG
		kprintf("failed: not accessible\n");
#endif
		goto eacces;
	}

	mflags = fs_tab[ino->c_super].m_flags;
	if (mflags & MS_NOEXEC)
		goto eacces;

	setftime(ino, A_TIME);

	/* Read in the ELF file header. */

	udata.u_offset = 0;
	udata.u_count = sizeof(ehdr);
	udata.u_base = (void*) &ehdr;
	udata.u_sysio = true;

	readi(ino, 0);
	if (udata.u_done != sizeof(ehdr)) {
#ifdef DEBUG
		kprintf("failed: could not read ELF header\n");
#endif
		goto enoexec;
	}

	if (!IS_ELF(ehdr)) {
#ifdef DEBUG
		kprintf("failed: not an ELF file\n");
#endif
		goto enoexec;
	}

#ifdef CONFIG_FLASH_PROGRAMS
	/* The code may be in the flash already, and what the data starts with. */

	fp = flashprog_find(ehdr.e_ident);
	if (fp) {
		dynamic = lomem = fp->top;
		stack = FLASH_STACK(fp);
		goto sized;
	}
#endif

	/* Read in the program headers. */

	{
		uint32_t psize = sizeof(Elf32_Phdr) * ehdr.e_phnum;

		if ((psize > (1<<BLKSHIFT)) || (ehdr.e_phentsize != sizeof(Elf32_Phdr))) {
#ifdef DEBUG
			kprintf("failed: too many phdrs / invalid phdr size\n");
#endif
			goto enoexec;
		}

		phdr = (Elf32_Phdr*) tmpbuf();
		udata.u_offset = ehdr.e_phoff;
		udata.u_count = psize;
		udata.u_base = (void*)phdr;
		udata.u_sysio = true;

		readi(ino, 0);
		if (udata.u_done != psize) {
#ifdef DEBUG
			kprintf("failed: could not read phdrs\n");
#endif
			goto enoexec;
		}
	}

	/* Scan the program headers to figure out where things are. */

	lomem = 0;
	dynamic = 0;
	for (int i=0; i<ehdr.e_phnum; i++) {
		Elf32_Phdr* ph = &phdr[i];
		switch (ph->p_type)
		{
			case PT_LOAD:
			{
				uaddr_t sectop = ph->p_vaddr + (uaddr_t)ALIGNUP(ph->p_memsz);
				if (sectop > lomem)
					lomem = sectop;
				break;
			}

			case PT_DYNAMIC:
			{
				dynamic = ph->p_vaddr;
				break;
			}

			case PT_GNU_STACK:
			{
				stack = ph->p_memsz ? (uaddr_t)ALIGNUP(ph->p_memsz) : USERSTACK;
				break;
			}
		}
	}
	if (dynamic == 0) {
#ifdef DEBUG
		kprintf("failed: no dynamic area\n");
#endif
		goto enoexec;
	}
#ifdef CONFIG_FLASH_PROGRAMS
sized:
	;
#endif
	/* Copy the command line arguments into temporary storage because we're about
	 * to trash userland. */

	ebuf = (struct s_argblk *) tmpbuf();
	if (args_read((uint8_t **) argv, &args) || rargs(envp, ebuf)) {
#ifdef DEBUG
		kprintf("failed: failed to read parameters\n");
#endif
		goto error;	/* E2BIG */
	}

	/* dynamic points at the load address of the relocation data; this is also
	 * the top of BSS. */
	uaddr_t stacksize = (stack ? stack : USERSTACK) + args_extra(&args);
	uaddr_t stacktop = (uaddr_t)ALIGNUP(dynamic) + stacksize;
	if ((stack > himem) || (stacktop > himem) || (lomem > himem)) {
#ifdef DEBUG
		kprintf("failed: out of memory (have %p, asked for %p)\n", himem, stacktop);
#endif
		goto enoexec;
	}
	if (stacktop > lomem)
		lomem = stacktop;

	udata.u_ptab->p_status = P_NOSLEEP;

	/* At this point we should call pagemap_realloc(), for this to work on a
	 * variable-sized process system. This must be the last test as it makes
	 * changes if it works. */

	if (pagemap_realloc(NULL, lomem))
		goto enomem;

	/* At this point, we are committed to reading in and
	 * executing the program. This call must not block. */

	close_on_exec();

#ifdef CONFIG_FLASH_PROGRAMS
	/* Relocated already, see flashprogs.py. */

	if (fp) {
		uint8_t* base = (uint8_t*) PROGLOAD + fp->data_at;
		uput((void*) fp->data, base, fp->data_size);
		uzero(base + fp->data_size, fp->top - fp->data_at - fp->data_size);
		flashprog_started(fp);
		goto loaded;
	}
#endif

	/* Now, load the data. */

	for (int i=0; i<ehdr.e_phnum; i++) {
		Elf32_Phdr* ph = &phdr[i];
		if ((ph->p_type == PT_LOAD) && ph->p_flags) {
			uaddr_t ssize = (uaddr_t)ALIGNUP(ph->p_filesz);
			uaddr_t base = PROGLOAD + ph->p_vaddr;
			udata.u_offset = ph->p_offset;
			udata.u_count = ssize;
			udata.u_base = (uint8_t*) base;
			udata.u_sysio = false;

#ifdef DEBUG
			kprintf("loading %p bytes from %p to %p\n", ssize, udata.u_offset, udata.u_base);
#endif

			if (valaddr_r(udata.u_base, udata.u_count) != udata.u_count) {
#ifdef DEBUG
				kprintf("failed: invalid address range\n");
#endif
				goto fatal;
			}

			readi(ino, 0);
			if (udata.u_done < ph->p_filesz) {
#ifdef DEBUG
				kprintf("failed: couldn't read program data\n");
#endif
				goto fatal;
			}

			if (ph->p_filesz != ph->p_memsz) {
#ifdef DEBUG
				kprintf("clearing %p to %p\n", base+ph->p_filesz, base+ph->p_memsz);
#endif
				uzero((uint8_t*) (PROGLOAD + ph->p_vaddr + ph->p_filesz), ph->p_memsz - ph->p_filesz);
			}
		}
	}

	/* Scan the dynamic area looking for the DT_REL and DT_RELCOUNT records. */

	Elf32_Rel* rel = NULL;
	uint32_t relsz = 0;
	Elf32_Dyn* dyn = (Elf32_Dyn*)(dynamic + PROGLOAD);
	while (dyn->d_tag != DT_NULL)
	{
		switch (dyn->d_tag)
		{
			case DT_REL:
				rel = (Elf32_Rel*)(dyn->d_un.d_ptr + PROGLOAD);
				break;

			case DT_RELSZ:
				relsz = dyn->d_un.d_val;
				break;
		}
		dyn++;
	}
	uint32_t relcount = relsz / sizeof(Elf32_Rel);
#ifdef DEBUG
	kprintf("found %d relocations at %p\n", relcount, rel);
#endif
		
	/* Relocate, if a relocation table was found. */

	while (relcount--)
	{
		if (rel->r_offset >= lomem) {
#ifdef DEBUG
			kprintf("failed: relocation not in binary\n");
#endif
			goto fatal;
		}
		if (plt_relocate_rel(rel, PROGLOAD)) {
#ifdef DEBUG
			kprintf("failed: relocation failed\n");
#endif
			goto fatal;
		}
		rel++;
	}

#ifdef CONFIG_FLASH_PROGRAMS
loaded:
#endif
#ifdef DEBUG
	kprintf("himem=%p lomem=%p (%p) dynamic=%p stacktop=%p\n",
			   himem, lomem, lomem+PROGLOAD, dynamic, stacktop);
#endif
	himem += PROGLOAD;
	lomem += PROGLOAD;
	dynamic += PROGLOAD;
	stacktop += PROGLOAD;

	/* Core dump and ptrace permission logic. */

#ifdef CONFIG_LEVEL_2
	/* Q: should uid == 0 mean we always allow core */
	if ((!(getperm(ino) & OTH_RD)) ||
		(ino->c_node.i_mode & (SET_UID | SET_GID)))
		udata.u_flags |= U_FLAG_NOCORE;
	else
		udata.u_flags &= ~U_FLAG_NOCORE;
#endif

	/* Clear the stack (the BSS has already been cleared by the loader). */

	uzero((void*)dynamic, stacksize);
#ifdef CONFIG_PROTECT
	/* A program that says how much stack it needs is held to it. An older one can
	 * have made room for more itself, below this. */
	udata.u_stacklow = stack ? (dynamic + 7) & ~7 : 0;
#endif

	if (!(mflags & MS_NOSUID)) {
		/* setuid, setgid if executable requires it */
		if (ino->c_node.i_mode & SET_UID)
			udata.u_euid = ino->c_node.i_uid;
		if (ino->c_node.i_mode & SET_GID)
			udata.u_egid = ino->c_node.i_gid;
	}

	/* Set initial break for program. */

	udata.u_break = (uaddr_t)ALIGNUP(stacktop);

	/* Turn off caught signals. */

	memset(udata.u_sigvec, 0, sizeof(udata.u_sigvec));

	/* Write back the arguments and environment. */

	int argc;
	uint8_t** nargv = args_write((uint8_t *) stacktop - sizeof(uaddr_t), &args, &argc);
	uint8_t** nenvp = wargs((char *) (nargv), ebuf, NULL);

	/* Fill in udata.u_name with program invocation name. */

	uget((void *) ugetp(nargv), udata.u_name, 8);
	memcpy(udata.u_ptab->p_name, udata.u_name, 8);

	uaddr_t entry = ehdr.e_entry + PROGLOAD;
#ifdef CONFIG_FLASH_PROGRAMS
	if (fp)
		entry = fp->entry;
	else
		flashprog_missed(ehdr.e_ident, udata.u_name);
#endif
	args_free(&args);
	if (ebuf)
		tmpfree(ebuf);
	if (phdr)
		tmpfree(phdr);
	i_deref(ino);

	/* Shove argc and the address of argv just below envp
	   FIXME: should flip them in crt0.S of app for R2L setups
	   so we can get rid of the ifdefs */

#ifdef CONFIG_CALL_R2L	/* Arguments are stacked the 'wrong' way around */
	uputp((uaddr_t) nargv, nenvp - 2);
	uputp((uaddr_t) argc, nenvp - 1);
#else
	uputp((uaddr_t) nargv, nenvp - 1);
	uputp((uaddr_t) argc, nenvp - 2);
#endif

	/* Set stack pointer for the program */

	udata.u_isp = udata.u_sp = nenvp - 2;

	/* Start execution (never returns) */

	udata.u_ptab->p_status = P_RUNNING;
	doexec(entry);

	/* Tidy up in various failure modes. */

fatal:
	/* Must not run userspace */
	udata.u_ptab->p_status = P_RUNNING;
	ssig(udata.u_ptab, SIGKILL);
error:
	args_free(&args);
	if (ebuf)
		tmpfree(ebuf);
	if (phdr)
		tmpfree(phdr);
	i_unlock_deref(ino);
	return -1;

enomem:
	/* The program that asked goes on */
	udata.u_ptab->p_status = P_RUNNING;
	udata.u_error = ENOMEM;
	goto error;

eacces:
	udata.u_error = EACCES;
	goto error;

enoexec:
	udata.u_error = ENOEXEC;
	goto error;
}

#undef name
#undef argv
#undef envp

