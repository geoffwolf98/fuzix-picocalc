/*
 *	A linker for FUZIX on the Cortex-M33: objects and libraries as GCC and
 *	our own compiler make them, to a program as the kernel loads it.
 *
 *	ld [-o out] [-L dir] file.o ... lib.a ... -lname ...
 *
 *	The first pass finds out which objects are needed, and gives each
 *	section its place. The second one reads the sections again and puts
 *	them in the image. A program starts at 0, and the kernel adds the real
 *	place to all the words that we list for it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

struct ehdr {
	uint8_t ident[16];
	uint16_t type, machine;
	uint32_t version, entry, phoff, shoff, flags;
	uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct shdr {
	uint32_t name, type, flags, addr, offset, size, link, info, align, entsize;
};

struct phdr {
	uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
};

struct esym {
	uint32_t name, value, size;
	uint8_t info, other;
	uint16_t shndx;
};

struct rel {
	uint32_t offset, info;
};

/* The parts of a program. The others have no address yet when they get here. */
enum { TEXT, DATA, BSS, PARTS, ABSOLUTE, COMMON, UNDEFINED, WEAK };

struct symbol {
	struct symbol *next;
	uint32_t value, size;
	uint8_t part, weak;	/* weak: another one may take its place */
	char name[1];
};

struct object {
	struct object *next;
	struct file *file;
	uint32_t at;		/* in the file */
	uint32_t *place;	/* for each section: its part << 28, and where in that */
};

struct file {
	struct file *next;
	const char *name;
	int fd;
	uint8_t *index;		/* the symbols of a library */
	uint8_t *used;		/* and which of them we have loaded */
};

#define NOWHERE	0xFFFFFFFF
#define NHASH	256

static struct symbol *hash[NHASH];
static struct object *objects, **last_object = &objects;
static struct file *files, **last_file = &files;
static uint32_t size[PARTS] = { 4, 0, 0 }, base[PARTS];
static uint8_t *image;
static uint32_t *fixes;
static unsigned nfixes, maxfixes, errors, wanted;
static const char *out = "a.out";
static const char *dirs[8];
static unsigned ndirs;

static void fatal(const char *a, const char *b)
{
	fprintf(stderr, "ld: %s%s%s\n", a, b ? ": " : "", b ? b : "");
	unlink(out);
	exit(1);
}

static void *get(unsigned n)
{
	void *p = malloc(n ? n : 1);

	if (p == NULL)
		fatal("not enough memory", NULL);
	return p;
}

static void read_at(struct file *f, uint32_t at, void *p, unsigned n)
{
	/* A read can be of less than 32 kB at once here */
	unsigned k;

	if (lseek(f->fd, at, SEEK_SET) == -1)
		fatal("cannot read", f->name);
	while (n) {
		k = n > 16384 ? 16384 : n;
		if (read(f->fd, p, k) != k)
			fatal("too short", f->name);
		p = (uint8_t *) p + k;
		n -= k;
	}
}

static void *load(struct file *f, uint32_t at, unsigned n)
{
	void *p = get(n);

	read_at(f, at, p, n);
	return p;
}

static struct symbol *find(const char *name, int make)
{
	unsigned h = 0;
	const char *p;
	struct symbol *s;

	for (p = name; *p; p++)
		h = h * 31 + (uint8_t) *p;
	h %= NHASH;
	for (s = hash[h]; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	if (!make)
		return NULL;
	s = get(sizeof(*s) + strlen(name));
	strcpy(s->name, name);
	s->next = hash[h];
	s->value = s->size = 0;
	s->part = WEAK;
	s->weak = 0;
	hash[h] = s;
	return s;
}

/* What the first pass keeps of a symbol of an object */
static void symbol(struct object *o, struct esym *e, const char *name)
{
	struct symbol *s;
	unsigned weak = e->info >> 4 == 2;
	uint32_t place;

	s = find(name, 1);
	if (e->shndx == 0) {
		if (!weak && s->part == WEAK) {
			s->part = UNDEFINED;
			wanted++;
		}
		return;
	}
	if (e->shndx == 0xFFF2) {	/* common: the value is the alignment */
		if (s->part < COMMON)
			return;
		if (s->part == UNDEFINED)
			wanted--;
		if (s->part != COMMON || s->value < e->value)
			s->value = e->value;
		if (s->size < e->size)
			s->size = e->size;
		s->part = COMMON;
		return;
	}
	if (s->part < COMMON && !s->weak) {
		if (!weak) {
			fprintf(stderr, "ld: %s: there are two of %s\n", o->file->name, name);
			errors++;
		}
		return;
	}
	if (s->part < COMMON && weak)
		return;
	if (s->part == UNDEFINED)
		wanted--;
	s->weak = weak;
	if (e->shndx == 0xFFF1) {
		s->part = ABSOLUTE;
		s->value = e->value;
		return;
	}
	place = o->place[e->shndx];
	if (place == NOWHERE)
		fatal("a symbol in a section that we do not use", name);
	s->part = place >> 28;
	s->value = (place & 0x0FFFFFFF) + e->value;
}

static void add_object(struct file *f, uint32_t at)
{
	struct ehdr h;
	struct shdr *sh, *s;
	struct object *o = get(sizeof(*o));
	struct esym *sym;
	char *str;
	unsigned i, n, part;

	read_at(f, at, &h, sizeof(h));
	if (memcmp(h.ident, "\177ELF\1\1", 6) || h.type != 1 || h.machine != 40)
		fatal("not an object for this processor", f->name);
	sh = load(f, at + h.shoff, h.shnum * sizeof(*sh));
	o->next = NULL;
	o->file = f;
	o->at = at;
	o->place = get(h.shnum * sizeof(uint32_t));
	*last_object = o;
	last_object = &o->next;
	for (i = 0, s = sh; i < h.shnum; i++, s++) {
		o->place[i] = NOWHERE;
		/* Has memory, and is not a table for exceptions */
		if (!(s->flags & 2) || (s->type != 1 && s->type != 8 && s->type != 14 && s->type != 15))
			continue;
		part = s->type == 8 ? BSS : s->flags & 1 ? DATA : TEXT;
		n = s->align ? s->align : 1;
		size[part] = (size[part] + n - 1) & ~(n - 1);
		o->place[i] = part << 28 | size[part];
		size[part] += s->size;
	}
	for (i = 0, s = sh; i < h.shnum; i++, s++) {
		if (s->type != 2)
			continue;
		sym = load(f, at + s->offset, s->size);
		str = load(f, at + sh[s->link].offset, sh[s->link].size);
		/* The local ones come first */
		for (n = s->info; n < s->size / sizeof(*sym); n++)
			symbol(o, sym + n, str + sym[n].name);
		free(str);
		free(sym);
	}
	free(sh);
}

static uint32_t big(const uint8_t *p)
{
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | p[2] << 8 | p[3];
}

static void add_file(const char *name, int fd)
{
	struct file *f = get(sizeof(*f));
	char h[60];
	unsigned n;

	f->next = NULL;
	f->name = name;
	f->fd = fd;
	f->index = NULL;
	*last_file = f;
	last_file = &f->next;
	read_at(f, 0, h, 8);
	if (memcmp(h, "!<arch>\n", 8)) {
		add_object(f, 0);
		return;
	}
	read_at(f, 8, h, 60);
	if (h[0] != '/' || h[1] != ' ')
		fatal("a library without an index", name);
	n = atol(h + 48);
	f->index = load(f, 68, n);
	n = big(f->index);
	f->used = get(n);
	memset(f->used, 0, n);
}

/* Takes what is wanted from a library, and what that needs, and so on */
static int search(struct file *f)
{
	unsigned i, n = big(f->index), more = 0;
	const char *name = (char *) f->index + 4 + 4 * n;
	struct symbol *s;

	for (i = 0; i < n && wanted; i++, name += strlen(name) + 1) {
		if (f->used[i])
			continue;
		s = find(name, 0);
		if (s == NULL || s->part != UNDEFINED)
			continue;
		f->used[i] = 1;
		more = 1;
		add_object(f, big(f->index + 4 + 4 * i) + 60);
		if (s->part == UNDEFINED)
			fatal("the index of the library is wrong", f->name);
	}
	return more;
}

static void open_library(const char *name)
{
	char *p;
	unsigned i;
	int fd;

	for (i = 0; i < ndirs; i++) {
		p = get(strlen(dirs[i]) + strlen(name) + 8);
		sprintf(p, "%s/lib%s.a", dirs[i], name);
		fd = open(p, O_RDONLY);
		if (fd != -1) {
			add_file(p, fd);
			return;
		}
		free(p);
	}
	fatal("no such library", name);
}

static void define(const char *name, unsigned part, uint32_t value)
{
	struct symbol *s = find(name, 0);

	if (s && s->part >= UNDEFINED) {
		if (s->part == UNDEFINED)
			wanted--;
		s->part = part;
		s->value = value;
	}
}

static void place_all(void)
{
	unsigned i;
	struct symbol *s;

	for (i = 0; i < NHASH; i++) {
		for (s = hash[i]; s; s = s->next) {
			if (s->part != COMMON)
				continue;
			size[BSS] = (size[BSS] + s->value - 1) & ~(s->value - 1);
			s->value = size[BSS];
			s->part = BSS;
			size[BSS] += s->size;
		}
	}
	base[TEXT] = 0;
	base[DATA] = (size[TEXT] + 7) & ~7;
	base[BSS] = (base[DATA] + size[DATA] + 7) & ~7;
	size[BSS] = (size[BSS] + 7) & ~7;
	define("__text_start", TEXT, 0);
	define("__text_end", TEXT, size[TEXT]);
	define("__data_start", DATA, 0);
	define("__data_end", DATA, size[DATA]);
	define("__bss_start", BSS, 0);
	define("__bss_end", BSS, size[BSS]);
	for (i = 0; i < NHASH && wanted; i++) {
		for (s = hash[i]; s; s = s->next) {
			if (s->part == UNDEFINED) {
				fprintf(stderr, "ld: %s is not defined\n", s->name);
				errors++;
			}
		}
	}
	if (errors)
		fatal("nothing made", NULL);
}

static uint32_t word(uint32_t at)
{
	uint32_t v;

	memcpy(&v, image + at, 4);
	return v;
}

/* The kernel adds the start of the program to this word */
static void fix(uint32_t at)
{
	if (nfixes == maxfixes) {
		maxfixes += maxfixes / 2 + 256;
		fixes = realloc(fixes, maxfixes * sizeof(*fixes));
		if (fixes == NULL)
			fatal("not enough memory", NULL);
	}
	fixes[nfixes++] = at;
}

static void relocate(struct object *o, uint32_t at, struct rel *r, struct esym *e, const char *str)
{
	struct symbol *s;
	uint32_t v, place = NOWHERE, p = at + r->offset;
	unsigned kind = r->info & 0xFF, fixed = 1;
	uint16_t a, b;
	int32_t d;

	if (kind == 0 || kind == 40)
		return;
	/* What it is about */
	if (e->info >> 4) {
		s = find(str + e->name, 1);
		v = s->value;
		if (s->part < PARTS) {
			v += base[s->part];
			fixed = 0;
		} else if (s->part == WEAK)
			v = 0;
	} else if (e->shndx == 0xFFF1)
		v = e->value;
	else {
		place = o->place[e->shndx];
		if (place == NOWHERE)
			fatal("a reference to a section that we do not use", o->file->name);
		v = e->value + base[place >> 28] + (place & 0x0FFFFFFF);
		fixed = 0;
	}
	switch (kind) {
	case 2:			/* ABS32 */
	case 38:		/* TARGET1 */
		v += word(p);
		memcpy(image + p, &v, 4);
		if (!fixed) {
			if (p & 3)
				fatal("an address in a word that is not aligned", o->file->name);
			fix(p);
		}
		break;
	case 3:			/* REL32 */
		v += word(p) - p;
		memcpy(image + p, &v, 4);
		break;
	case 10:		/* THM_CALL */
	case 30:		/* THM_JUMP24 */
		memcpy(&a, image + p, 2);
		memcpy(&b, image + p + 2, 2);
		if (fixed) {		/* a weak one that is not there: do nothing */
			a = 0xBF00;
			b = 0xBF00;
		} else {
			/* The offset that is there, usually -4 */
			d = (a & 0x3FF) << 12 | (b & 0x7FF) << 1;
			if (a & 0x400) {
				d |= (b >> 13 & 1) << 23 | (b >> 11 & 1) << 22;
				d -= 1 << 24;
			} else
				d |= (~b >> 13 & 1) << 23 | (~b >> 11 & 1) << 22;
			d += (v & ~1) - p;
			if (d < -(1 << 24) || d >= 1 << 24)
				fatal("a call that is too far", o->file->name);
			a = 0xF000 | (d < 0) << 10 | (d >> 12 & 0x3FF);
			b = (b & 0xD000) | (d >> 1 & 0x7FF);
			if ((d >> 23 & 1) == (d < 0))
				b |= 0x2000;
			if ((d >> 22 & 1) == (d < 0))
				b |= 0x0800;
		}
		memcpy(image + p, &a, 2);
		memcpy(image + p + 2, &b, 2);
		break;
	default:
		fprintf(stderr, "ld: %s: relocation %u is not known, use -mword-relocations\n", o->file->name, kind);
		errors++;
	}
}

static void put_object(struct object *o)
{
	struct ehdr h;
	struct shdr *sh, *s;
	struct rel r[32];
	struct esym *sym = NULL;
	char *str = NULL;
	uint32_t at, to, p;
	unsigned i, k, n;

	read_at(o->file, o->at, &h, sizeof(h));
	sh = load(o->file, o->at + h.shoff, h.shnum * sizeof(*sh));
	for (i = 0, s = sh; i < h.shnum; i++, s++) {
		if (s->type == 2) {
			sym = load(o->file, o->at + s->offset, s->size);
			str = load(o->file, o->at + sh[s->link].offset, sh[s->link].size);
		}
		p = o->place[i];
		if (p != NOWHERE && s->type != 8)
			read_at(o->file, o->at + s->offset, image + base[p >> 28] + (p & 0x0FFFFFFF), s->size);
	}
	for (i = 0, s = sh; i < h.shnum; i++, s++) {
		if (s->type != 9 || s->info >= h.shnum || o->place[s->info] == NOWHERE)
			continue;
		p = o->place[s->info];
		to = base[p >> 28] + (p & 0x0FFFFFFF);
		at = o->at + s->offset;
		for (n = s->size / sizeof(*r); n; n -= k) {
			k = n > 32 ? 32 : n;
			read_at(o->file, at, r, k * sizeof(*r));
			at += k * sizeof(*r);
			for (p = 0; p < k; p++)
				relocate(o, to, r + p, sym + (r[p].info >> 8), str);
		}
	}
	free(str);
	free(sym);
	free(sh);
}

static void put(int fd, const void *p, unsigned n)
{
	unsigned k;

	while (n) {
		k = n > 16384 ? 16384 : n;
		if (write(fd, p, k) != k)
			fatal("cannot write", out);
		p = (const uint8_t *) p + k;
		n -= k;
	}
}

static uint32_t stack = 4096;

static void write_out(uint32_t entry)
{
	static struct ehdr h = { "\177ELF\1\1\1", 3, 40, 1, 0, sizeof(struct ehdr), 0, 0x05000200,
		sizeof(struct ehdr), sizeof(struct phdr), 4, sizeof(struct shdr), 0, 0 };
	struct phdr ph[4];
	uint32_t dyn[8], top = base[BSS] + size[BSS], n = base[DATA] + size[DATA];
	struct rel r[32];
	unsigned i, k;
	int fd;

	/* What the kernel reads is a multiple of 4 */
	n = (n + 3) & ~3;
	h.entry = entry;
	memset(ph, 0, sizeof(ph));
	ph[0].type = 2;
	ph[0].flags = 6;
	ph[1].type = 1;
	ph[1].offset = sizeof(h) + sizeof(ph);
	ph[1].filesz = n;
	ph[1].memsz = top;
	ph[1].flags = 7;
	ph[2].type = 1;
	ph[2].vaddr = top;
	ph[2].offset = ph[1].offset + n;
	ph[2].filesz = ph[2].memsz = sizeof(dyn) + nfixes * sizeof(*r);
	ph[2].flags = 6;
	ph[0].vaddr = ph[2].vaddr;
	ph[0].offset = ph[2].offset;
	ph[0].filesz = ph[0].memsz = sizeof(dyn);
	/* How much stack it needs: the kernel stops it if it uses more */
	ph[3].type = 0x6474e551;
	ph[3].memsz = stack;
	ph[3].flags = 6;
	for (i = 0; i < 4; i++) {
		ph[i].paddr = ph[i].vaddr;
		ph[i].align = 4;
	}
	dyn[0] = 17;			/* where the list is, */
	dyn[1] = top + sizeof(dyn);
	dyn[2] = 18;			/* how long that is, */
	dyn[3] = nfixes * sizeof(*r);
	dyn[4] = 19;			/* and one of it */
	dyn[5] = sizeof(*r);
	dyn[6] = dyn[7] = 0;
	unlink(out);
	fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0777);
	if (fd == -1)
		fatal("cannot make", out);
	put(fd, &h, sizeof(h));
	put(fd, ph, sizeof(ph));
	put(fd, image, n);
	put(fd, dyn, sizeof(dyn));
	for (i = 0; i < nfixes; i += k) {
		for (k = 0; k < 32 && i + k < nfixes; k++) {
			r[k].offset = fixes[i + k];
			r[k].info = 23;
		}
		put(fd, r, k * sizeof(*r));
	}
	if (close(fd))
		fatal("cannot write", out);
}

int main(int argc, char *argv[])
{
	unsigned more, sizes = 0;
	struct file *f;
	struct object *o;
	struct symbol *s;
	const char *a;
	int i, fd;

	for (i = 1; i < argc; i++)
		if (argv[i][0] == '-' && argv[i][1] == 'L' && ndirs < 8)
			dirs[ndirs++] = argv[i] + 2;
	/* Where it starts, and what the first word of a program is */
	find("_start", 1)->part = UNDEFINED;
	find("__sighandler", 1)->part = UNDEFINED;
	wanted = 2;
	for (i = 1; i < argc; i++) {
		a = argv[i];
		if (a[0] != '-') {
			fd = open(a, O_RDONLY);
			if (fd == -1)
				fatal("cannot open", a);
			add_file(a, fd);
		} else if (a[1] == 'o' && i + 1 < argc)
			out = argv[++i];
		else if (a[1] == 'z')
			stack = strtoul(a + 2, NULL, 10);	/* cc looked at it */
		else if (a[1] == 'l')
			open_library(a + 2);
		else if (a[1] == 't')
			sizes = 1;
		else if (a[1] != 'L')
			fatal("option", a);
	}
	do {
		more = 0;
		for (f = files; f; f = f->next)
			if (f->index)
				more |= search(f);
	} while (more && wanted);
	for (f = files; f; f = f->next) {
		if (f->index) {
			free(f->index);
			free(f->used);
		}
	}
	place_all();
	image = get(base[BSS] + 8);
	memset(image, 0, base[BSS] + 8);
	for (o = objects; o; o = o->next)
		put_object(o);
	s = find("__sighandler", 0);
	more = s->value + base[s->part];
	memcpy(image, &more, 4);
	fix(0);
	if (errors)
		fatal("nothing made", NULL);
	s = find("_start", 0);
	/* Odd: it is Thumb code. The kernel takes it as it is. */
	write_out((s->value + base[s->part]) | 1);
	if (sizes)
		printf("%s: code %u, data %u, empty %u\n", out, (unsigned) size[TEXT], (unsigned) size[DATA], (unsigned) size[BSS]);
	return 0;
}
