/*
 *	The Cortex-M33 for the second pass: Thumb code with the usual ARM rules
 *	for calls (soft float), so that programs can use a library that another
 *	compiler made. It writes an ELF object, there is no assembler.
 *
 *	A value is in r0, a double in r0 and r1. Something simple can be loaded
 *	in any register without a change to the others. What has to wait goes on
 *	the stack. The arguments that came in registers are stored below those
 *	on the stack, locals below that, and all are found from sp.
 *
 *	There are no 32 bit constants with an address in the instructions, as
 *	the loader of FUZIX can only change whole words: addresses are in words
 *	behind each function.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "symtab.h"
#include "compiler.h"
#include "backend.h"
#include "stack.h"

#define SP	13
#define LR	14

enum { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL };

/* ---- What goes in the object ---- */

struct buf {
	uint8_t *p;
	unsigned len, max;
};

struct reloc {
	unsigned at;
	unsigned sym;		/* a symbol, or LABEL and its number */
	unsigned char sec, kind;
};

struct sym {
	unsigned name, value;
	unsigned char sec, global, func, used;
	unsigned short idx;
};

struct label {
	unsigned off;
	unsigned sec;
};

#define LABEL	0x80000000U
#define R_ABS32	2
#define R_CALL	10

static struct buf sec[5];		/* A_CODE, A_DATA, A_BSS, A_LITERAL */
static unsigned cur = A_CODE;
static struct buf relocs, syms, strs, labels;
static short *symof;			/* by the number that the first pass gave a name */

static void *room(struct buf *b, unsigned n)
{
	void *r;

	if (b->len + n > b->max) {
		b->max = b->len + n + b->max / 2 + 512;
		b->p = realloc(b->p, b->max);
		if (b->p == NULL)
			error("out of memory");
	}
	r = b->p + b->len;
	if (n)
		memset(r, 0, n);
	b->len += n;
	return r;
}

static void align(unsigned s, unsigned n)
{
	n = -sec[s].len & (n - 1);
	if (s == A_BSS)
		sec[s].len += n;
	else
		room(&sec[s], n);
}

static void put(unsigned v, unsigned n)
{
	uint8_t *p;

	if (cur == A_BSS)
		error("data in bss");
	for (p = room(&sec[cur], n); n--; v >>= 8)
		*p++ = v;
}

static struct sym *symbols(void)
{
	return (struct sym *) syms.p;
}

/* A symbol by its name, for our own use */
static unsigned symbol(const char *name)
{
	unsigned i, n = syms.len / sizeof(struct sym);
	struct sym *s;

	for (i = 0; i < n; i++)
		if (strcmp((char *) strs.p + symbols()[i].name, name) == 0)
			return i;
	i = strs.len;
	strcpy(room(&strs, strlen(name) + 1), name);
	s = room(&syms, sizeof(struct sym));
	s->name = i;
	return n;
}

static unsigned name_symbol(unsigned id)
{
	id &= 0x7FFF;
	if (symof[id] < 0)
		symof[id] = symbol(namestr(id | 0x8000));
	return symof[id];
}

static void add_reloc(unsigned at, unsigned s, unsigned kind)
{
	struct reloc *r = room(&relocs, sizeof(*r));

	r->at = at;
	r->sym = s;
	r->sec = cur;
	r->kind = kind;
	if (!(s & LABEL))
		symbols()[s].used = 1;
}

/* ---- Instructions ---- */

static unsigned text_len(void)
{
	return sec[A_CODE].len;
}

static void op16(unsigned v)
{
	uint8_t *p = room(&sec[A_CODE], 2);
	p[0] = v;
	p[1] = v >> 8;
}

static void op32(unsigned a, unsigned b)
{
	op16(a);
	op16(b);
}

static void patch16(unsigned at, unsigned v)
{
	sec[A_CODE].p[at] = v;
	sec[A_CODE].p[at + 1] = v >> 8;
}

static void mov(unsigned d, unsigned s)
{
	if (d != s)
		op16(0x4600 | s << 3 | (d & 7) | (d & 8) << 4);
}

/* A constant of 32 bits as the 12 bits that an instruction has for it */
static int modimm(unsigned v)
{
	unsigned i, b = v & 0xFF;

	if (v < 256)
		return v;
	if (v == (b | b << 16))
		return 0x100 | b;
	if (v == b * 0x01010101U)
		return 0x300 | b;
	b = v >> 8 & 0xFF;
	if (v == (b << 8 | b << 24))
		return 0x200 | b;
	for (i = 8; i < 32; i++) {
		b = v << i | v >> (32 - i);
		if (b >= 0x80 && b < 0x100)
			return i << 7 | (b & 0x7F);
	}
	return -1;
}

static void imm(unsigned d, unsigned v)
{
	int m;

	if (d < 8 && v < 256) {
		op16(0x2000 | d << 8 | v);
		return;
	}
	m = modimm(v);
	if (m >= 0)
		op32(0xF04F | (m >> 11) << 10, (m >> 8 & 7) << 12 | d << 8 | (m & 0xFF));
	else if ((m = modimm(~v)) >= 0)
		op32(0xF06F | (m >> 11) << 10, (m >> 8 & 7) << 12 | d << 8 | (m & 0xFF));
	else {
		op32(0xF240 | (v >> 11 & 1) << 10 | (v >> 12 & 15), (v >> 8 & 7) << 12 | d << 8 | (v & 0xFF));
		if (v >> 16)
			op32(0xF2C0 | (v >> 27 & 1) << 10 | v >> 28, (v >> 24 & 7) << 12 | d << 8 | (v >> 16 & 0xFF));
	}
}

/* d = n + v, without the flags. Uses d if v is large, so d is not n then. */
static void add_imm(unsigned d, unsigned n, int v)
{
	unsigned u = v < 0 ? -(unsigned) v : v;

	if (v == 0)
		mov(d, n);
	else if (n == SP && d == SP && u < 512 && !(u & 3))
		op16((v < 0 ? 0xB080 : 0xB000) | u >> 2);
	else if (n == SP && d < 8 && v > 0 && u < 1024 && !(u & 3))
		op16(0xA800 | d << 8 | u >> 2);
	else if (n == d && d < 8 && u < 256)
		op16((v < 0 ? 0x3800 : 0x3000) | d << 8 | u);
	else if (u < 4096)
		op32((v < 0 ? 0xF2A0 : 0xF200) | (u >> 11) << 10 | n, (u >> 8 & 7) << 12 | d << 8 | (u & 0xFF));
	else if (d == n) {
		imm(12, v);
		op32(0xEB00 | n, d << 8 | 12);
	} else {
		imm(d == SP ? 12 : d, v);
		op32(0xEB00 | n, d << 8 | (d == SP ? 12 : d));
	}
}

/* ---- Labels and branches of a function ---- */

struct place {
	unsigned kind, n;
	int pos, same;		/* -1: not known yet; the one that it is the same as */
};

struct branch {
	unsigned at, to;
	int cond;		/* -1: an entry of a switch table, at a place in the literals */
};

struct word {
	unsigned sym;
	int off;
	int hi;
};

struct ref {
	unsigned at, word;
};

static struct buf places, branches, words, refs;
static unsigned own_label;

#define PLACES	((struct place *) places.p)

static unsigned place(unsigned kind, unsigned n)
{
	unsigned i = places.len / sizeof(struct place), k;
	struct place *p;

	/* The latest are the ones that are used most */
	for (k = i; k-- > 0;)
		if (PLACES[k].n == n && PLACES[k].kind == kind)
			return k;
	p = room(&places, sizeof(*p));
	p->kind = kind;
	p->n = n;
	p->pos = p->same = -1;
	return i;
}

static unsigned new_place(void)
{
	return place(1, own_label++);
}

/* The labels are a letter, or _g and the number of a name */
static unsigned tail_kind(const char *t)
{
	if (t[1] == 'g')
		return 0x10000 | atoi(t + 2);
	return t[1];
}

static void here(unsigned p)
{
	PLACES[p].pos = text_len();
}

static void branch(unsigned cond, unsigned to)
{
	struct branch *b;
	int d = PLACES[to].pos;

	if (d >= 0) {
		d -= text_len() + 4;
		if (cond == AL ? d >= -2048 : d >= -256) {
			op16(cond == AL ? 0xE000 | (d >> 1 & 0x7FF) : 0xD000 | cond << 8 | (d >> 1 & 0xFF));
			return;
		}
	}
	b = room(&branches, sizeof(*b));
	b->at = text_len();
	b->to = to;
	b->cond = cond;
	op32(0, 0);
}

static void fix_branches(void)
{
	struct branch *b = (struct branch *) branches.p;
	struct branch *e = (struct branch *) (branches.p + branches.len);
	unsigned p, s, j1, j2;
	int d;

	for (; b < e; b++) {
		p = b->to;
		while (PLACES[p].pos < 0 && PLACES[p].same >= 0)
			p = PLACES[p].same;
		if (PLACES[p].pos < 0)
			error("label");
		if (b->cond < 0) {
			uint32_t v = PLACES[p].pos | 1;
			memcpy(sec[A_LITERAL].p + b->at, &v, 4);
			continue;
		}
		d = PLACES[p].pos - (int) (b->at + 4);
		s = d < 0;
		if (b->cond == AL) {
			j1 = !((d >> 23 & 1) ^ s);
			j2 = !((d >> 22 & 1) ^ s);
			patch16(b->at, 0xF000 | s << 10 | (d >> 12 & 0x3FF));
			patch16(b->at + 2, 0x9000 | j1 << 13 | j2 << 11 | (d >> 1 & 0x7FF));
		} else {
			patch16(b->at, 0xF000 | s << 10 | b->cond << 6 | (d >> 12 & 0x3F));
			patch16(b->at + 2, 0x8000 | (d >> 18 & 1) << 13 | (d >> 19 & 1) << 11 | (d >> 1 & 0x7FF));
		}
	}
	branches.len = places.len = 0;
}

/* ---- Addresses, which are words behind the code ---- */

static void address(unsigned d, unsigned s, int off)
{
	struct word *w = (struct word *) words.p;
	unsigned i, n = words.len / sizeof(*w);
	struct ref *r;

	for (i = 0; i < n && (w[i].sym != s || w[i].off != off); i++);
	if (i == n) {
		w = room(&words, sizeof(*w));
		w->sym = s;
		w->off = off;
	}
	r = room(&refs, sizeof(*r));
	r->at = text_len();
	r->word = i;
	op32(0xF8DF, d << 12);
}

static void put_words(void)
{
	struct ref *r = (struct ref *) refs.p;
	struct ref *e = (struct ref *) (refs.p + refs.len);
	struct word *w;
	unsigned base, i, n, save = cur;

	if (words.len == 0)
		return;
	cur = A_CODE;
	if (text_len() & 2)
		op16(0xBF00);
	base = text_len();
	for (; r < e; r++) {
		n = base + 4 * r->word - (r->at + 4 & ~3);
		if (n > 4095)
			error("expression too large");
		patch16(r->at + 2, sec[A_CODE].p[r->at + 3] << 8 | n);
	}
	n = words.len / sizeof(*w);
	for (i = 0; i < n; i++) {
		w = (struct word *) words.p + i;
		add_reloc(text_len(), w->sym, R_ABS32);
		put(w->off, 4);
	}
	words.len = refs.len = 0;
	cur = save;
}

/* The words have to be within 4 kB of their use */
static void check_words(void)
{
	unsigned p;

	if (refs.len && text_len() - ((struct ref *) refs.p)->at > 2000) {
		p = new_place();
		branch(AL, p);
		put_words();
		here(p);
	}
}

/* ---- The function that is made now ---- */

static unsigned frame;		/* bytes of locals */
static unsigned args;		/* bytes of arguments, 0 if it has none */
static unsigned depth;		/* what else is on the stack below them */

#define DBL(t)		((t) == DOUBLE)
#define WIDE(t)		(((t) & ~UNSIGNED) == CLONGLONG)
#define PAIR(t)		(DBL(t) || WIDE(t))	/* these have two registers */
#define STRUCTURE(t)	(IS_STRUCT(t) && !PTR(t))

static void call(const char *name)
{
	unsigned save = cur;

	cur = A_CODE;
	add_reloc(text_len(), symbol(name), R_CALL);
	cur = save;
	op32(0xF7FF, 0xFFFE);
}

static void push(unsigned t)
{
	op16(PAIR(t) ? 0xB403 : 0xB401);
	depth += PAIR(t) ? 8 : 4;
}

/* Into register r and for a double the next one */
static void pop(unsigned t, unsigned r)
{
	op16(0xBC00 | (PAIR(t) ? 3 : 1) << r);
	depth -= PAIR(t) ? 8 : 4;
}

static void move(unsigned t, unsigned d, unsigned s)
{
	mov(d, s);
	if (PAIR(t))
		mov(d + 1, s + 1);
}

static unsigned size(unsigned t)
{
	if (PTR(t) || !IS_SIMPLE(t))
		return 4;
	switch (t) {
	case CCHAR:
	case UCHAR:
		return 1;
	case CSHORT:
	case USHORT:
		return 2;
	case CLONG:
	case ULONG:
	case FLOAT:
		return 4;
	case DOUBLE:
	case CLONGLONG:
	case ULONGLONG:
		return 8;
	}
	error("size");
	return 0;
}

static unsigned is_signed(unsigned t)
{
	return !PTR(t) && IS_SIMPLE(t) && !(t & UNSIGNED);
}

static unsigned is_float(unsigned t)
{
	return t == FLOAT || t == DOUBLE;
}

/* Load or store register r with a value of type t at register b + off */
static void memory(unsigned store, unsigned t, unsigned r, unsigned b, int off)
{
	if (stack_low())
		error("too complex");
	static const unsigned short narrow[6] = { 0x7800, 0x8800, 0x6800, 0x7000, 0x8000, 0x6000 };
	static const unsigned short wide[6] = { 0xF890, 0xF8B0, 0xF8D0, 0xF880, 0xF8A0, 0xF8C0 };
	unsigned n = size(t), k = n >> 1, sign;

	if (n == 8) {
		if (b != SP && b == r && !store) {
			memory(0, CLONG, r + 1, b, off + 4);
			memory(0, CLONG, r, b, off);
		} else {
			memory(store, CLONG, r, b, off);
			memory(store, CLONG, r + 1, b, off + 4);
		}
		return;
	}
	if (off < 0 || off > 4095 - 4) {
		/* An offset like that is rare */
		imm(12, off);
		op32(0xEB00 | b, 12 << 8 | 12);
		b = 12;
		off = 0;
	}
	if (store)
		k += 3;
	sign = !store && n < 4 && is_signed(t);
	if (b == SP && n == 4 && off < 1024 && r < 8 && !(off & 3))
		op16((store ? 0x9000 : 0x9800) | r << 8 | off >> 2);
	else if (!sign && b < 8 && r < 8 && !(off & (n - 1)) && off < 32 * n)
		op16(narrow[k] | off / n << 6 | b << 3 | r);
	else
		op32(wide[k] | (sign ? 0x100 : 0) | b, r << 12 | off);
}

/* ---- Trees ---- */

static void gen(struct node *n);
static void gen_branch(struct node *n, unsigned sense, unsigned to);

static unsigned is_const(struct node *n)
{
	return n->op == T_CONSTANT && !is_float(n->type) && !WIDE(n->type);
}

/* Can one register do this, a pair for a double, without a change to others? */
static unsigned simple(struct node *n)
{
	if (stack_low())
		error("too complex");
	switch (n->op) {
	case T_CONSTANT:
	case T_NAME:
	case T_LABEL:
	case T_LOCAL:
	case T_ARGUMENT:
		return 1;
	case T_DEREF:
		return simple(n->right);
	case T_PLUS:
		return !is_float(n->type) && !WIDE(n->type) && is_const(n->right) && simple(n->left);
	case T_CAST:
		return !is_float(n->type) && !is_float(n->right->type)
			&& !WIDE(n->type) && !WIDE(n->right->type) && simple(n->right);
	}
	return 0;
}

static int local_offset(struct node *n)
{
	if (n->op == T_ARGUMENT)
		return depth + frame + 8 + n->value;
	return depth + n->value;
}

static void gen_to(struct node *n, unsigned r);

/* The address n as a register and an offset. r is free for that. If it is not
   simple then it is made in r0, and that has to be free as well. */
static unsigned base(struct node *n, unsigned r, int *off)
{
	*off = 0;
	while (n->op == T_PLUS && is_const(n->right)) {
		*off += n->right->value;
		n = n->left;
	}
	if (n->op == T_LOCAL || n->op == T_ARGUMENT) {
		*off += local_offset(n);
		return SP;
	}
	if (simple(n))
		gen_to(n, r);
	else {
		gen(n);
		mov(r, 0);
	}
	return r;
}

static void narrow(unsigned t, unsigned r)
{
	if (PTR(t) || !IS_SIMPLE(t))
		return;
	switch (t) {
	case CCHAR:
		op16(0xB240 | r << 3 | r);
		break;
	case UCHAR:
		op16(0xB2C0 | r << 3 | r);
		break;
	case CSHORT:
		op16(0xB200 | r << 3 | r);
		break;
	case USHORT:
		op16(0xB280 | r << 3 | r);
		break;
	}
}

/* Integers and pointers from one type to another */
static void int_cast(unsigned to, unsigned from, unsigned r)
{
	if (to == VOID || STRUCTURE(to) || size(to) == 4)
		return;
	if (size(to) < size(from) || (size(to) == size(from) && to != from)
			|| (is_signed(from) && !is_signed(to)))
		narrow(to, r);
}

static void gen_to(struct node *n, unsigned r)
{
	if (stack_low())
		error("too complex");
	int off;
	unsigned b;

	switch (n->op) {
	case T_CONSTANT:
		imm(r, n->value);
		if (PAIR(n->type))
			imm(r + 1, n->value >> 32);
		break;
	case T_NAME:
		address(r, name_symbol(n->snum), n->value);
		break;
	case T_LABEL:
		address(r, LABEL | (n->val2 + 0x100), n->value);
		break;
	case T_LOCAL:
	case T_ARGUMENT:
		add_imm(r, SP, local_offset(n));
		break;
	case T_DEREF:
		if (STRUCTURE(n->type)) {
			gen_to(n->right, r);
			break;
		}
		b = base(n->right, r, &off);
		if (n->type != VOID)
			memory(0, n->type, r, b, off);
		break;
	case T_PLUS:
		b = base(n, r, &off);
		add_imm(r, b, off);
		break;
	case T_CAST:
		gen_to(n->right, r);
		int_cast(n->type, n->right->type, r);
		break;
	default:
		error("gen_to");
	}
}

static void cast(unsigned to, unsigned from)
{
	if (to == VOID || STRUCTURE(to) || to == from)
		return;
	if (is_float(from)) {
		if (is_float(to))
			call(DBL(to) ? "__aeabi_f2d" : "__aeabi_d2f");
		else if (WIDE(to)) {
			if (to == ULONGLONG)
				call(DBL(from) ? "__aeabi_d2ulz" : "__aeabi_f2ulz");
			else
				call(DBL(from) ? "__aeabi_d2lz" : "__aeabi_f2lz");
		} else {
			/* The smaller ones by way of an int, as others do it */
			if (to == ULONG || PTR(to))
				call(DBL(from) ? "__aeabi_d2uiz" : "__aeabi_f2uiz");
			else
				call(DBL(from) ? "__aeabi_d2iz" : "__aeabi_f2iz");
			narrow(to, 0);
		}
	} else if (is_float(to)) {
		if (from == ULONGLONG)
			call(DBL(to) ? "__aeabi_ul2d" : "__aeabi_ul2f");
		else if (from == CLONGLONG)
			call(DBL(to) ? "__aeabi_l2d" : "__aeabi_l2f");
		else if (from == ULONG || PTR(from))
			call(DBL(to) ? "__aeabi_ui2d" : "__aeabi_ui2f");
		else
			call(DBL(to) ? "__aeabi_i2d" : "__aeabi_i2f");
	} else if (WIDE(to)) {
		if (WIDE(from))
			return;
		if (is_signed(from))
			op16(0x17C1);		/* asrs r1, r0, #31 */
		else
			imm(1, 0);
	} else
		int_cast(to, from, 0);
}

/* The two sides of n: the left one in r0, the right one in r1, or in r2 and r3
   if it is a double. */
static void sides(struct node *l, struct node *r)
{
	unsigned to = PAIR(l->type) || PAIR(r->type) ? 2 : 1;

	if (simple(r)) {
		gen(l);
		gen_to(r, to);
	} else if (simple(l)) {
		gen(r);
		move(r->type, to, 0);
		gen_to(l, 0);
	} else {
		gen(l);
		push(l->type);
		gen(r);
		move(r->type, to, 0);
		pop(l->type, 0);
	}
}

static int log2of(unsigned v)
{
	int i;

	for (i = 0; i < 32; i++)
		if (v == 1U << i)
			return i;
	return -1;
}

/* r0 = r0 op r1, for floating point as the library has it */
static void float_op(unsigned op, unsigned t)
{
	static char name[] = "__aeabi_dadd";

	name[8] = DBL(t) ? 'd' : 'f';
	strcpy(name + 9, op == T_PLUS ? "add" : op == T_MINUS ? "sub" : op == T_STAR ? "mul" : "div");
	call(name);
}

/* The same for 64 bits: r0, r1 and r2, r3. The count of a shift is in r2. */
static void wide_op(unsigned op, unsigned t)
{
	switch (op) {
	case T_PLUS:
		op32(0x1880, 0x4159);	/* adds r0, r0, r2; adcs r1, r3 */
		break;
	case T_MINUS:
		op32(0x1A80, 0x4199);	/* subs r0, r0, r2; sbcs r1, r3 */
		break;
	case T_AND:
		op32(0x4010, 0x4019);
		break;
	case T_OR:
		op32(0x4310, 0x4319);
		break;
	case T_HAT:
		op32(0x4050, 0x4059);
		break;
	case T_STAR:
		call("__aeabi_lmul");
		break;
	case T_LTLT:
		call("__aeabi_llsl");
		break;
	case T_GTGT:
		call(is_signed(t) ? "__aeabi_lasr" : "__aeabi_llsr");
		break;
	case T_SLASH:
	case T_PERCENT:
		call(is_signed(t) ? "__aeabi_ldivmod" : "__aeabi_uldivmod");
		if (op == T_PERCENT)
			move(t, 0, 2);
		break;
	default:
		error("operator");
	}
}

/* r0 = r0 op the constant v. Returns 0 if it has to be in a register. */
static unsigned const_op(unsigned op, unsigned t, unsigned v)
{
	int m = modimm(v);

	switch (op) {
	case T_MINUS:
		v = -v;
		/* fall through */
	case T_PLUS:
		add_imm(0, 0, v);
		return 1;
	case T_LTLT:
		if (v > 31)
			return 0;
		if (v)
			op16(v << 6);
		return 1;
	case T_GTGT:
		if (v > 31)
			return 0;
		if (v)
			op16((is_signed(t) ? 0x1000 : 0x0800) | v << 6);
		return 1;
	case T_STAR:
		m = log2of(v);
		if (m < 0)
			return 0;
		return const_op(T_LTLT, t, m);
	case T_SLASH:
		m = log2of(v);
		if (m < 0 || is_signed(t))
			return 0;
		return const_op(T_GTGT, t, m);
	case T_PERCENT:
		if (log2of(v) < 0 || is_signed(t))
			return 0;
		return const_op(T_AND, t, v - 1);
	case T_AND:
		if (v == 0xFF) {
			narrow(UCHAR, 0);
			return 1;
		}
		if (v == 0xFFFF) {
			narrow(USHORT, 0);
			return 1;
		}
		if (m < 0)
			return 0;
		op32(0xF000 | (m >> 11) << 10, (m >> 8 & 7) << 12 | (m & 0xFF));
		return 1;
	case T_OR:
		if (m < 0)
			return 0;
		op32(0xF040 | (m >> 11) << 10, (m >> 8 & 7) << 12 | (m & 0xFF));
		return 1;
	case T_HAT:
		if (m < 0)
			return 0;
		op32(0xF080 | (m >> 11) << 10, (m >> 8 & 7) << 12 | (m & 0xFF));
		return 1;
	}
	return 0;
}

/* r0 = r0 op r1, of type t */
static void reg_op(unsigned op, unsigned t)
{
	if (is_float(t)) {
		float_op(op, t);
		return;
	}
	if (WIDE(t)) {
		wide_op(op, t);
		return;
	}
	switch (op) {
	case T_PLUS:
		op16(0x1840);
		break;
	case T_MINUS:
		op16(0x1A40);
		break;
	case T_AND:
		op16(0x4008);
		break;
	case T_OR:
		op16(0x4308);
		break;
	case T_HAT:
		op16(0x4048);
		break;
	case T_STAR:
		op16(0x4348);
		break;
	case T_LTLT:
		op16(0x4088);
		break;
	case T_GTGT:
		op16(is_signed(t) ? 0x4108 : 0x40C8);
		break;
	case T_SLASH:
		op32(is_signed(t) ? 0xFB90 : 0xFBB0, 0xF0F1);
		break;
	case T_PERCENT:
		op32(is_signed(t) ? 0xFB90 : 0xFBB0, 0xF2F1);	/* r2 = r0 / r1 */
		op32(0xFB01, 0x0012);				/* r0 -= r1 * r2 */
		break;
	default:
		error("operator");
	}
}

static void binary(struct node *n)
{
	if (stack_low())
		error("too complex");
	struct node *l = n->left, *r = n->right, *x;
	unsigned op = n->op, t = n->type;
	int k;

	/* The type of a shift is that of its left side, which is the same */
	if (!is_float(t) && !WIDE(t)) {
		if (is_const(l) && (op == T_PLUS || op == T_STAR || op == T_AND || op == T_OR || op == T_HAT)) {
			x = l;
			l = r;
			r = x;
		}
		if (is_const(r)) {
			gen(l);
			if (!const_op(op, t, r->value)) {
				imm(1, r->value);
				reg_op(op, t);
			}
			return;
		}
		/* An index that is times 2, 4 or 8 */
		if (op == T_PLUS && r->op == T_STAR && is_const(r->right) && (k = log2of(r->right->value)) > 0) {
			sides(l, r->left);
			op32(0xEB00, (k >> 2) << 12 | (k & 3) << 6 | 1);
			return;
		}
	}
	sides(l, r);
	reg_op(op, t);
}

/* Compares, and returns the condition for "true" */
static unsigned compare(struct node *n)
{
	if (stack_low())
		error("too complex");
	static const char *const fun[] = { "eq", "eq", "lt", "le", "gt", "ge" };
	static const unsigned char sgn[] = { EQ, NE, LT, LE, GT, GE };
	static const unsigned char uns[] = { EQ, NE, CC, LS, HI, CS };
	char name[16];
	unsigned t = n->left->type, i;
	int m;

	switch (n->op) {
	case T_EQEQ:	i = 0; break;
	case T_BANGEQ:	i = 1; break;
	case T_LT:	i = 2; break;
	case T_LTEQ:	i = 3; break;
	case T_GT:	i = 4; break;
	default:	i = 5;
	}
	if (is_float(t)) {
		sides(n->left, n->right);
		strcpy(name, "__aeabi_dcmp");
		name[8] = DBL(t) ? 'd' : 'f';
		strcat(name, fun[i]);
		call(name);
		op16(0x2800);
		return i == 1 ? EQ : NE;
	}
	if (WIDE(t)) {
		if (i < 2) {
			sides(n->left, n->right);
			op16(0x4290);		/* cmp r0, r2 */
			op32(0xBF08, 0x4299);	/* it eq; cmpeq r1, r3 */
			return i;
		}
		/* Only "less" and "not less" can be known from this */
		if (i == 3 || i == 4)
			sides(n->right, n->left);
		else
			sides(n->left, n->right);
		op32(0x4290, 0x4199);		/* cmp r0, r2; sbcs r1, r3 */
		if (is_signed(t))
			return i == 2 || i == 4 ? LT : GE;
		return i == 2 || i == 4 ? CC : CS;
	}
	if (is_const(n->right)) {
		gen(n->left);
		m = modimm(n->right->value);
		if ((uint32_t) n->right->value < 256)
			op16(0x2800 | n->right->value);
		else if (m >= 0)
			op32(0xF1B0 | (m >> 11) << 10, (m >> 8 & 7) << 12 | 0xF00 | (m & 0xFF));
		else if ((m = modimm(-n->right->value)) >= 0)	/* cmn */
			op32(0xF110 | (m >> 11) << 10, (m >> 8 & 7) << 12 | 0xF00 | (m & 0xFF));
		else {
			imm(1, n->right->value);
			op16(0x4288);
		}
	} else {
		sides(n->left, n->right);
		op16(0x4288);
	}
	if (is_signed(t) && is_signed(n->right->type))
		return sgn[i];
	return uns[i];
}

static unsigned is_compare(unsigned op)
{
	return op == T_EQEQ || op == T_BANGEQ || op == T_LT || op == T_GT || op == T_LTEQ || op == T_GTEQ;
}

/* Goes to a place if the truth of n is that of sense, and else just on */
static void gen_branch(struct node *n, unsigned sense, unsigned to)
{
	if (stack_low())
		error("too complex");
	unsigned p, c;

	switch (n->op) {
	case T_BOOL:
		gen_branch(n->right, sense, to);
		return;
	case T_BANG:
		gen_branch(n->right, !sense, to);
		return;
	case T_ANDAND:
	case T_OROR:
		if ((n->op == T_OROR) == sense) {
			gen_branch(n->left, sense, to);
			gen_branch(n->right, sense, to);
		} else {
			p = new_place();
			gen_branch(n->left, !sense, p);
			gen_branch(n->right, sense, to);
			here(p);
		}
		return;
	case T_CONSTANT:
		c = n->value != 0;
		if (DBL(n->type))
			c = n->value << 1 != 0;
		if (c == sense)
			branch(AL, to);
		return;
	case T_COMMA:
		gen(n->left);
		gen_branch(n->right, sense, to);
		return;
	}
	if (is_compare(n->op))
		c = compare(n);
	else {
		gen(n);
		/* Minus zero is zero too */
		if (is_float(n->type)) {
			if (DBL(n->type)) {
				op32(0xEA50, 0x0041);	/* orrs r0, r0, r1, lsl #1 */
			} else
				op16(0x0040);		/* lsls r0, r0, #1 */
		} else if (WIDE(n->type))
			op16(0x4308);		/* orrs r0, r1 */
		else
			op16(0x2800);
		c = NE;
	}
	branch(sense ? c : c ^ 1, to);
}

/* The truth of n, as 0 or 1 */
static void truth(struct node *n)
{
	if (stack_low())
		error("too complex");
	unsigned p, q, c;

	while (n->op == T_BOOL)
		n = n->right;
	if (is_compare(n->op)) {
		c = compare(n);
		op16(0xBF00 | c << 4 | (c & 1 ? 4 : 0xC));	/* ite c */
		op16(0x2001);
		op16(0x2000);
		return;
	}
	if (n->op == T_BANG && !is_float(n->right->type) && !WIDE(n->right->type) && n->right->op != T_ANDAND
	    && n->right->op != T_OROR && !is_compare(n->right->op) && n->right->op != T_BANG && n->right->op != T_BOOL) {
		gen(n->right);
		op32(0xFAB0, 0xF080);		/* clz r0, r0 */
		op16(0x0940);			/* lsrs r0, r0, #5 */
		return;
	}
	p = new_place();
	q = new_place();
	gen_branch(n, 0, p);
	imm(0, 1);
	branch(AL, q);
	here(p);
	imm(0, 0);
	here(q);
}

/* The value in r0 (and r1) goes to the address n. Uses r2 and r3. */
static void store(unsigned t, struct node *n)
{
	int off;
	unsigned b = base(n, 2, &off);

	memory(1, t, 0, b, off);
}

/* An address that is a register and an offset: what is left without that */
static struct node *without(struct node *n, int *off)
{
	*off = 0;
	while (n->op == T_PLUS && is_const(n->right)) {
		*off += n->right->value;
		n = n->left;
	}
	return n;
}

static void assign(struct node *n)
{
	struct node *l = n->left, *r = n->right;
	unsigned t = n->type;
	int off;

	if (simple(l)) {
		gen(r);
		store(t, l);
		return;
	}
	l = without(l, &off);
	gen(l);
	if (simple(r)) {
		mov(2, 0);
		gen_to(r, 0);
	} else {
		push(CLONG);
		gen(r);
		pop(CLONG, 2);
	}
	memory(1, t, 0, 2, off);
}

/* x op= y, and also x++ and x-- */
static void op_assign(struct node *n, unsigned op, unsigned post)
{
	struct node *l = n->left, *r = n->right;
	unsigned lt = n->type, t, shift = op == T_LTLT || op == T_GTGT, direct = simple(l), b;
	unsigned known = is_const(r);
	int off;

	/* The type that it is done in */
	if (PTR(lt))
		t = ULONG;
	else {
		t = lt < CLONG ? CLONG : lt;
		if (!shift && !PTR(r->type) && r->type > t)
			t = r->type;
	}
	if (is_float(t) || WIDE(t))
		known = 0;
	if (n->flags & NORETURN)
		post = 0;
	if (!direct) {
		l = without(l, &off);
		gen(l);
		push(CLONG);
	}
	if (!known) {
		gen(r);
		if (!shift)
			cast(t, r->type);
		/* It has to wait if the left side needs help from the library */
		if (is_float(t) && lt != t) {
			push(t);
		} else
			move(t, PAIR(t) ? 2 : 1, 0);
	}
	if (direct) {
		b = base(l, 0, &off);
		memory(0, lt, 0, b, off);
	} else {
		memory(0, CLONG, 0, SP, !known && is_float(t) && lt != t ? size(t) : 0);
		memory(0, lt, 0, 0, off);
	}
	cast(t, lt);
	if (!known && is_float(t) && lt != t)
		pop(t, PAIR(t) ? 2 : 1);
	if (post)
		push(t);
	if (!known || !const_op(op, t, r->value)) {
		if (known)
			imm(1, r->value);
		reg_op(op, t);
	}
	/* A small one is right in memory in any case */
	if (is_float(t) || is_float(lt) || (size(lt) < 4 && !(n->flags & NORETURN) && !post))
		cast(lt, t);
	if (direct) {
		store(lt, l);
	} else {
		memory(0, CLONG, 2, SP, post ? size(t) : 0);
		b = 2;
		memory(1, lt, 0, b, off);
	}
	if (post)
		pop(t, 0);
	if (!direct) {
		add_imm(SP, SP, 4);
		depth -= 4;
	}
}

/*
 *	A call. The tree has the last argument at the top. An argument has the
 *	place in memory that it would have if all were on the stack; what is in
 *	the first 16 bytes goes in registers. Those that are not simple are made
 *	first and wait on the stack, except the last of them.
 */
#define MAX_ARG	32

static void function(struct node *n)
{
	struct node *arg[MAX_ARG], *a = n->left, *f = n->right;
	unsigned at[MAX_ARG];
	unsigned count = 0, i, off = 0, wait = 0, out, total, last = MAX_ARG, w;
	unsigned named = f->op == T_NAME && f->value == 0;

	while (a) {
		if (count == MAX_ARG)
			error("too many arguments");
		if (a->op == T_ARGCOMMA) {
			arg[count++] = a->right;
			a = a->left;
		} else {
			arg[count++] = a;
			break;
		}
	}
	/* The first one in the list is the first argument */
	for (i = 0; i < count; i++) {
		if (PAIR(arg[i]->type))
			off = off + 7 & ~7;
		at[i] = off;
		off += PAIR(arg[i]->type) ? 8 : 4;
	}
	out = off > 16 ? off - 16 : 0;
	if (!named)
		wait = 8;
	for (i = 0; i < count; i++) {
		if (at[i] < 16 && !simple(arg[i])) {
			if (last == MAX_ARG)
				last = i;
			else
				wait += 8;
		}
	}
	total = wait + out;
	total += depth + total & 4;		/* sp is a multiple of 8 in a call */
	add_imm(SP, SP, -total);
	depth += total;
	if (!named) {
		gen(f);
		memory(1, CLONG, 0, SP, 0);
	}
	w = named ? 0 : 8;
	for (i = count; i-- > 0;) {
		if (at[i] >= 16) {
			gen(arg[i]);
			memory(1, PAIR(arg[i]->type) ? DOUBLE : CLONG, 0, SP, wait + at[i] - 16);
		} else if (!simple(arg[i])) {
			gen(arg[i]);
			if (i != last) {
				memory(1, PAIR(arg[i]->type) ? DOUBLE : CLONG, 0, SP, w);
				w += 8;
			} else
				move(arg[i]->type, at[i] / 4, 0);
		}
	}
	/* The same order again */
	w = named ? 0 : 8;
	for (i = count; i-- > 0;) {
		if (at[i] >= 16)
			continue;
		if (simple(arg[i]))
			gen_to(arg[i], at[i] / 4);
		else if (i != last) {
			memory(0, PAIR(arg[i]->type) ? DOUBLE : CLONG, at[i] / 4, SP, w);
			w += 8;
		}
	}
	if (!named)
		memory(0, CLONG, 12, SP, 0);
	add_imm(SP, SP, wait);
	depth -= wait;
	if (named) {
		w = cur;
		cur = A_CODE;
		add_reloc(text_len(), name_symbol(f->snum), R_CALL);
		cur = w;
		op32(0xF7FF, 0xFFFE);
	} else
		op16(0x47E0);			/* blx r12 */
	add_imm(SP, SP, total - wait);
	depth -= total - wait;
}

static void gen(struct node *n)
{
	if (stack_low())
		error("too complex");
	unsigned p, q, op = n->op;
	int off;

	if (simple(n)) {
		if (!(n->flags & NORETURN) || (n->flags & (SIDEEFFECT | IMPURE)))
			gen_to(n, 0);
		return;
	}
	if (is_compare(op)) {
		truth(n);
		return;
	}
	switch (op) {
	case T_NULL:
		break;
	case T_DEREF:
		if (STRUCTURE(n->type) || n->type == VOID) {
			gen(n->right);
			break;
		}
		p = base(n->right, 0, &off);
		memory(0, n->type, 0, p, off);
		break;
	case T_PLUS:
	case T_MINUS:
	case T_STAR:
	case T_SLASH:
	case T_PERCENT:
	case T_AND:
	case T_OR:
	case T_HAT:
	case T_LTLT:
	case T_GTGT:
		binary(n);
		break;
	case T_NEGATE:
		gen(n->right);
		if (is_float(n->type)) {
			p = DBL(n->type) ? 1 : 0;
			op32(0xF080 | p, 0x4000 | p << 8);	/* eor rp, rp, #0x80000000 */
		} else {
			op16(0x4240);			/* negs r0, r0 */
			if (WIDE(n->type))
				op32(0xEB61, 0x0141);	/* sbc r1, r1, r1, lsl #1 */
		}
		break;
	case T_TILDE:
		gen(n->right);
		op16(0x43C0);
		if (WIDE(n->type))
			op16(0x43C9);
		break;
	case T_BOOL:
	case T_BANG:
	case T_ANDAND:
	case T_OROR:
		truth(n);
		break;
	case T_CAST:
		gen(n->right);
		cast(n->type, n->right->type);
		break;
	case T_COMMA:
		gen(n->left);
		gen(n->right);
		break;
	case T_QUESTION:
		p = new_place();
		q = new_place();
		gen_branch(n->left, 0, p);
		gen(n->right->left);
		branch(AL, q);
		here(p);
		gen(n->right->right);
		here(q);
		break;
	case T_EQ:
		assign(n);
		break;
	case T_COPY:
		sides(n->left, n->right);
		imm(2, n->value);
		p = depth & 4;
		if (p)
			add_imm(SP, SP, -4);
		call("memcpy");
		if (p)
			add_imm(SP, SP, 4);
		break;
	case T_PLUSPLUS:
		op_assign(n, T_PLUS, 1);
		break;
	case T_MINUSMINUS:
		op_assign(n, T_MINUS, 1);
		break;
	case T_PLUSEQ:
		op_assign(n, T_PLUS, 0);
		break;
	case T_MINUSEQ:
		op_assign(n, T_MINUS, 0);
		break;
	case T_STAREQ:
		op_assign(n, T_STAR, 0);
		break;
	case T_SLASHEQ:
		op_assign(n, T_SLASH, 0);
		break;
	case T_PERCENTEQ:
		op_assign(n, T_PERCENT, 0);
		break;
	case T_ANDEQ:
		op_assign(n, T_AND, 0);
		break;
	case T_OREQ:
		op_assign(n, T_OR, 0);
		break;
	case T_HATEQ:
		op_assign(n, T_HAT, 0);
		break;
	case T_SHLEQ:
		op_assign(n, T_LTLT, 0);
		break;
	case T_SHREQ:
		op_assign(n, T_GTGT, 0);
		break;
	case T_CLEANUP:
		gen(n->left);
		break;
	case T_FUNCCALL:
		function(n);
		break;
	default:
		fprintf(stderr, "operator %x\n", op);
		error("not known");
	}
}

/* Where a condition goes if it is false. What follows a condition says where
   that is, or where to go if it is true. */
static int when_false = -1;

void gen_tree(struct node *n)
{
	check_words();
	if ((n->flags & CCONLY) && (n->op == T_BOOL || n->op == T_CONSTANT)) {
		when_false = new_place();
		gen_branch(n, 0, when_false);
	} else
		gen(n);
	if (depth)
		error("stack");
}

void gen_jfalse(const char *tail, unsigned n)
{
	unsigned to = place(tail_kind(tail), n);

	if (when_false < 0)
		error("condition");
	PLACES[when_false].same = to;
	when_false = -1;
}

void gen_jtrue(const char *tail, unsigned n)
{
	branch(AL, place(tail_kind(tail), n));
	here(when_false);
	when_false = -1;
}

void gen_jump(const char *tail, unsigned n)
{
	branch(AL, place(tail_kind(tail), n));
}

void gen_label(const char *tail, unsigned n)
{
	here(place(tail_kind(tail), n));
}

/* ---- Functions ---- */

void gen_prologue(const char *name)
{
	struct sym *s;
	unsigned i = symbol(name);

	align(A_CODE, 4);
	s = symbols() + i;
	s->sec = A_CODE;
	s->func = 1;
	s->value = text_len();
	depth = 0;
}

void gen_frame(unsigned size, unsigned aframe)
{
	frame = size + 7 & ~7;
	args = aframe || (func_flags & F_VARARG);
	if (args)
		op16(0xB40F);		/* push {r0-r3} */
	op16(0xB508);			/* push {r3, lr}, to keep a multiple of 8 */
	add_imm(SP, SP, -frame);
}

static void leave(void)
{
	add_imm(SP, SP, frame);
	if (args) {
		op32(0xF8DD, 0xE004);	/* ldr lr, [sp, #4] */
		op16(0xB006);		/* add sp, #24 */
		op16(0x4770);		/* bx lr */
	} else
		op16(0xBD08);		/* pop {r3, pc} */
}

void gen_epilogue(unsigned size, unsigned argsize)
{
	leave();
	put_words();
	fix_branches();
}

unsigned gen_exit(const char *tail, unsigned n)
{
	leave();
	return 1;
}

/*
 *	A switch: a table with the number of cases, then for each one the value
 *	and where it goes, and then where the rest goes.
 */
static unsigned switch_value;		/* the values of the cases are next */

#define SWITCH_LABEL	0x40000000U

void gen_switch(unsigned n, unsigned type)
{
	unsigned loop, rest;

	address(1, LABEL | SWITCH_LABEL | n, 0);
	op16(0xC908);			/* ldmia r1!, {r3} */
	loop = new_place();
	rest = new_place();
	here(loop);
	op16(0x3B01);			/* subs r3, #1 */
	branch(MI, rest);
	op32(0xE8F1, 0x2C02);		/* ldrd r2, r12, [r1], #8 */
	op16(0x4282);			/* cmp r2, r0 */
	branch(NE, loop);
	op16(0x4760);			/* bx r12 */
	here(rest);
	op32(0xF8D1, 0xC000);		/* ldr r12, [r1] */
	op16(0x4760);
}

static struct buf switches;		/* where each one is in the literals */

void gen_switchdata(unsigned n, unsigned size)
{
	unsigned need = (n + 1) * 4;

	align(cur, 4);
	if (switches.len < need)
		room(&switches, need - switches.len);
	((uint32_t *) switches.p)[n] = sec[cur].len;
	put(size, 4);
	switch_value = 1;
}

void gen_case_label(unsigned tag, unsigned entry)
{
	here(place(0x20000 | entry, tag));
}

void gen_case(unsigned tag, unsigned entry)
{
	gen_case_label(tag, entry);
}

void gen_case_data(unsigned tag, unsigned entry)
{
	struct branch *b = room(&branches, sizeof(*b));

	b->at = sec[A_LITERAL].len;
	b->to = place(0x20000 | entry, tag);
	b->cond = -1;
	/* From the start of the code */
	add_reloc(sec[cur].len, LABEL | A_CODE, R_ABS32);
	put(0, 4);
	switch_value = entry != 0;
}

/* ---- Data ---- */

void gen_segment(unsigned s)
{
	cur = s;
}

void gen_export(const char *name)
{
	unsigned i = symbol(name);

	symbols()[i].global = 1;
}

void gen_data_label(const char *name, unsigned a)
{
	unsigned i = symbol(name);

	align(cur, a);
	symbols()[i].sec = cur;
	symbols()[i].value = sec[cur].len;
}

/* In a reference 1 to 4 are the sections, and the labels start at 0x100 */
#define SECTIONS	4

static void define_label(unsigned n)
{
	unsigned need = (n + 1) * sizeof(struct label);

	if (labels.len < need)
		room(&labels, need - labels.len);
	((struct label *) labels.p)[n].off = sec[cur].len;
	((struct label *) labels.p)[n].sec = cur;
}

void gen_literal(unsigned n)
{
	if (n == 0)
		return;
	if (cur != A_LITERAL)
		align(cur, 8);
	define_label(n);
}

void gen_space(unsigned n)
{
	if (cur == A_BSS)
		sec[cur].len += n;
	else
		room(&sec[cur], n);
}

void gen_text_data(struct node *n)
{
	add_reloc(sec[cur].len, LABEL | (n->val2 + 0x100), R_ABS32);
	put(n->value, 4);
}

void gen_name(struct node *n)
{
	add_reloc(sec[cur].len, name_symbol(n->snum), R_ABS32);
	put(n->value, 4);
}

void gen_value(unsigned type, uint64_t value)
{
	if (switch_value) {
		switch_value = 0;
		put(value, 4);
	} else if (size(type) == 8) {
		put(value, 4);
		put(value >> 32, 4);
	} else
		put(value, size(type));
}

/* ---- The file ---- */

struct shdr {
	uint32_t name, type, flags, addr, off, size, link, info, align, entsize;
};

struct esym {
	uint32_t name, value, size;
	uint8_t info, other;
	uint16_t shndx;
};

static const char shnames[] = "\0.text\0.data\0.bss\0.rodata\0.rel.text\0.rel.data\0.rel.rodata\0.symtab\0.strtab";

static unsigned shname(const char *s)
{
	unsigned i;

	for (i = 1; strcmp(shnames + i, s); i += strlen(shnames + i) + 1);
	return i;
}

static unsigned pos;

static void out(const void *p, unsigned n)
{
	static const char zero[4];

	if ((n && fwrite(p, 1, n, stdout) != n) || fwrite(zero, 1, -n & 3, stdout) != (-n & 3))
		error("write");
	pos += n + 3 & ~3;
}

void gen_start(void)
{
	unsigned i;

	symof = malloc(sizeof(short) * MAXNAME);
	if (symof == NULL)
		error("out of memory");
	for (i = 0; i < MAXNAME; i++)
		symof[i] = -1;
	strcpy(room(&strs, 1), "");
}

/* What a label is: a section and an offset in it */
static unsigned find_label(unsigned n, unsigned *off)
{
	struct label *l;

	n &= ~LABEL;
	*off = 0;
	if (n & SWITCH_LABEL) {
		*off = ((uint32_t *) switches.p)[n & ~SWITCH_LABEL];
		return A_LITERAL;
	}
	if (n < 0x100)
		return n;
	n -= 0x100;
	l = (struct label *) labels.p + n;
	if ((n + 1) * sizeof(*l) > labels.len || l->sec == 0)
		error("no such label");
	*off = l->off;
	return l->sec;
}

void gen_end(void)
{
	static uint32_t eh[13] = { 0x464C457F, 0x00010101, 0, 0, 1 | 40 << 16, 1, 0, 0, 0,
		0x05000000, 52, 40 << 16, 10 | 9 << 16 };
	struct shdr sh[10];
	struct esym es;
	struct sym *s;
	struct reloc *r, *re = (struct reloc *) (relocs.p + relocs.len);
	unsigned i, k, n = syms.len / sizeof(struct sym), idx = SECTIONS + 1, locals, name;
	uint32_t v[2];
	unsigned off;

	/* Numbers for the symbols: first the sections, then our own, then the rest */
	for (k = 0; k < 2; k++) {
		if (k == 1)
			locals = idx;
		for (s = symbols(), i = 0; i < n; i++, s++) {
			if ((s->global || s->sec == 0) != k || (s->sec == 0 && !s->used))
				continue;
			s->idx = idx++;
		}
	}
	/* Labels become a section, and the offset is added to what is there */
	for (r = (struct reloc *) relocs.p; r < re; r++) {
		if (r->sym & LABEL) {
			k = find_label(r->sym, &off);
			memcpy(v, sec[r->sec].p + r->at, 4);
			v[0] += off;
			memcpy(sec[r->sec].p + r->at, v, 4);
			r->sym = k;
		} else
			r->sym = symbols()[r->sym].idx;
	}
	memset(sh, 0, sizeof(sh));
	out(eh, 52);
	for (i = A_CODE; i <= A_LITERAL; i++) {
		static const char *const names[] = { 0, ".text", ".data", ".bss", ".rodata" };
		sh[i].name = shname(names[i]);
		sh[i].type = i == A_BSS ? 8 : 1;
		sh[i].flags = i == A_CODE ? 6 : i == A_LITERAL ? 2 : 3;
		sh[i].off = pos;
		sh[i].size = sec[i].len;
		sh[i].align = 8;
		if (i != A_BSS)
			out(sec[i].p, sec[i].len);
	}
	for (i = 5; i < 8; i++) {
		static const char *const names[] = { ".rel.text", ".rel.data", ".rel.rodata" };
		k = i == 7 ? A_LITERAL : i - 4;
		sh[i].name = shname(names[i - 5]);
		sh[i].type = 9;
		sh[i].off = pos;
		sh[i].link = 8;
		sh[i].info = k;
		sh[i].align = 4;
		sh[i].entsize = 8;
		for (r = (struct reloc *) relocs.p; r < re; r++) {
			if (r->sec != k)
				continue;
			v[0] = r->at;
			v[1] = r->sym << 8 | r->kind;
			out(v, 8);
		}
		sh[i].size = pos - sh[i].off;
	}
	sh[8].name = shname(".symtab");
	sh[8].type = 2;
	sh[8].off = pos;
	sh[8].link = 9;
	sh[8].info = locals;
	sh[8].align = 4;
	sh[8].entsize = 16;
	memset(&es, 0, sizeof(es));
	out(&es, 16);
	for (i = 1; i <= SECTIONS; i++) {
		es.info = 3;
		es.shndx = i;
		out(&es, 16);
	}
	name = sizeof(shnames);
	for (k = 0; k < 2; k++) {
		for (s = symbols(), i = 0; i < n; i++, s++) {
			if ((s->global || s->sec == 0) != k || (s->sec == 0 && !s->used))
				continue;
			es.name = name + s->name;
			es.value = s->value | s->func;
			es.info = k << 4 | (s->func ? 2 : s->sec ? 1 : 0);
			es.shndx = s->sec;
			out(&es, 16);
		}
	}
	sh[8].size = pos - sh[8].off;
	/* The names of the sections and of the symbols are in one table */
	sh[9].name = shname(".strtab");
	sh[9].type = 3;
	sh[9].off = pos;
	sh[9].size = name + strs.len;
	sh[9].align = 1;
	if (fwrite(shnames, 1, name, stdout) != name)
		error("write");
	pos += name;
	out(strs.p, strs.len);
	/* out() filled up what it wrote itself, not the names before */
	while (pos & 3) {
		putchar(0);
		pos++;
	}
	eh[8] = pos;
	out(sh, sizeof(sh));
	fflush(stdout);
	if (fseek(stdout, 0, SEEK_SET) || (out(eh, 52), fflush(stdout)) || ferror(stdout))
		error("write");
}

/* Nothing is changed before */
struct node *gen_rewrite_node(struct node *n)
{
	return n;
}

struct node *gen_rewrite(struct node *n)
{
	return n;
}
