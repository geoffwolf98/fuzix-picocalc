/*
 *	This is the main block for the code generator. It provides the
 *	basic parsing functions to make life easy for the target code
 *	generator. A target is not required to use this, it can work the
 *	tree/header mix any way it wants.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>

#include "symtab.h"
#include "compiler.h"
#include "backend.h"
#include "stack.h"

int sym_fd = -1;


static unsigned process_one_block(uint8_t * h);

static const char *argv0;

void error(const char *p)
{
	fprintf(stderr, "%s: error: %s\n", argv0, p);
	exit(1);
}

static void xread(int fd, void *buf, int len)
{
	if (read(fd, buf, len) != len)
		error("short read");
}

/* The output of the first pass. Returns 0 at the end. */
static unsigned in(void *buf, unsigned len)
{
	static uint8_t block[512];
	static int at, have;
	uint8_t *p = buf;

	while (len--) {
		if (at == have) {
			at = 0;
			have = read(0, block, sizeof(block));
			if (have <= 0) {
				have = 0;
				if (p != buf)
					error("short read");
				return 0;
			}
		}
		*p++ = block[at++];
	}
	return 1;
}

static void need(void *buf, unsigned len)
{
	if (!in(buf, len))
		error("short read");
}

/*
 *	Name symbol table.
 *
 *	We can just cache bits of this in cc2 if we actually get tight on
 *	space. It's not a big deal as we only use names for global and static
 *	objects.
 */

#define NCACHE_SIZE	32
static struct name names[NCACHE_SIZE];
static struct name *nhead;
static unsigned max_name;

char *namestr(register unsigned n)
{
	register struct name *np = nhead;
	register struct name *prev = NULL;
	while (np) {
		if (np->id == n) {
			if (prev) {
				prev->next = np->next;
				np->next = nhead;
				nhead = np;
			}
			return np->name;
		}
		prev = np;
		np = np->next;
	}
	/* Hack for now we need to pick a better node */
	if (lseek(sym_fd, 2 + sizeof(struct name) * (n & 0x7FFF), 0) < 0)
		error("seeksym");
	xread(sym_fd, prev, sizeof(struct name));
	prev->next = NULL;
	return prev->name;
}

static void init_name_cache(void)
{
	register unsigned i;
	register struct name *np = names;
	for (i = 0; i < NCACHE_SIZE - 1; i++) {
		np->next = np + 1;
		np++;
	}
	np->next = NULL;
	nhead = names;
}

/*
 *	Expression tree nodes
 */
static struct node node_table[NUM_NODES];
static struct node *nodes;

struct node *new_node(void)
{
	register struct node *n;
	if (nodes == NULL)
		error("Too many nodes");
	n = nodes;
	nodes = n->right;
	n->left = n->right = NULL;
	n->value = 0;
	n->flags = 0;
	return n;
}

void free_node(register struct node *n)
{
	n->right = nodes;
	nodes = n;
}

void init_nodes(void)
{
	register int i;
	register struct node *n = node_table;
	for (i = 0; i < NUM_NODES; i++)
		free_node(n++);
}

void free_tree(register struct node *n)
{
	if (stack_low())
		error("too complex");
	if (n->left)
		free_tree(n->left);
	if (n->right)
		free_tree(n->right);
	free_node(n);
}

/* Small stack of segments so we can untangle literals etc */

static unsigned segs[MAX_SEG];
static unsigned *segp = segs;
static unsigned last_seg;

static void push_area(unsigned s)
{
	if (segp == &segs[MAX_SEG])
		error("pua");
	*segp++ = last_seg;
	if (last_seg != s) {
		gen_segment(s);
		last_seg = s;
	}
}

static void pop_area(void)
{
	if (segp == segs)
		error("poa");
	segp--;
	/* Last pop is to "nothing" so we don't need to act */
	if (segp > segs && last_seg != *segp) {
		gen_segment(*segp);
		last_seg = *segp;
	}
}

/* I/O buffering stuff can wait - as can switching to a block write method */
static struct node *load_tree(void)
{
	if (stack_low())
		error("too complex");
	register struct node *n = new_node();
	need(n, sizeof(struct node));

	/* The values off disk are old pointers or NULL, that's good enough
	   to use as a load flag */
	if (n->left)
		n->left = load_tree();
	if (n->right)
		n->right = load_tree();
	return n;
}



static struct node *rewrite_tree(register struct node *n)
{
	if (stack_low())
		error("too complex");
	register unsigned f = 0;
	if (n->left) {
		n->left = rewrite_tree(n->left);
		f |= n->left->flags;
	}
	if (n->right) {
		n->right = rewrite_tree(n->right);
		f |= n->right->flags;
	}
	if (f & (SIDEEFFECT | IMPURE))
		n->flags |= IMPURE;
	/* Convert LVAL flag into pointer type */
	if (n->flags & LVAL)
		n->type++;
	/* Turn any remaining object references (functions) into pointer type
	   and mark them specially so the backends can type them when needed
	   (eg Nova) */
	if (IS_FUNCTION(n->type))
		n->type = PTRTO|FUNC;
	return gen_rewrite_node(n);
}


static unsigned process_expression(void)
{
	register struct node *n = load_tree();
	unsigned t;
	n = gen_rewrite(n);
	n = rewrite_tree(n);
	gen_tree(n);
	t = n->type;
	free_tree(n);
	return t;
}

static unsigned compile_expression(void)
{
	uint8_t h[2];
	unsigned t;
	/* We can end up with literal headers before the expression if the
	   expression is something like if (x = "eep"). Process up to and
	   including our expression */
	do {
		need(h, 2);
		t = process_one_block(h);
	} while (h[1] != '^');
	return t;
}

/*
 *	Process the header blocks. We call out to the target to let it
 *	handle the needs of the platform.
 */

static unsigned func_ret;
static unsigned frame_len;
static unsigned argframe_len;
static unsigned func_ret_used;
unsigned func_flags;

static void process_literal(unsigned id)
{
	unsigned char c;
	register unsigned char shifted = 0;

	gen_literal(id);

	/* A series of bytes terminated by a 0 marker. Internal
	   zero is quoted, undo the quoting and turn it into data */
	while (1) {
		need(&c, 1);
		if (c == 0) {
			break;
		}
		if (c == 255 && !shifted) {
			shifted = 1;
			continue;
		}
		if (shifted && c == 254)
			c = 0;
		shifted = 0;
		gen_value(UCHAR, c);
	}
}

static void process_header(void)
{
	struct header h;
	static char tbuf[16];

	need(&h, sizeof(struct header));

	switch (h.h_type) {
	case H_EXPORT:
		gen_export(namestr(h.h_name));
		break;
	case H_FUNCTION:
		push_area(A_CODE);
		gen_prologue(namestr(h.h_data));
		func_ret = h.h_name;
		func_ret_used = 0;
		break;
	case H_FRAME:
		frame_len = h.h_name;
		func_flags = h.h_data;
		gen_frame(h.h_name, argframe_len);
		break;
	case H_ARGFRAME:
		argframe_len = h.h_name;
		break;
	case H_FUNCTION | H_FOOTER:
		if (func_ret_used)
			gen_label("_r", h.h_name);
		gen_epilogue(frame_len, argframe_len);
		pop_area();
		break;
	case H_FOR:
		compile_expression();
		/* We will loop back to the conditional */
		gen_label("_l", h.h_name);
		/* A blank conditional on the for is a C oddity and means 'always true' */
		if (compile_expression() != VOID) {
			/* Exit the loop if false */
			gen_jfalse("_b", h.h_name);
		}
		/* Jump top the main body if not */
		gen_jump("_n", h.h_name);
		/* We continue with the final clause of the for */
		gen_label("_c", h.h_name);
		compile_expression();
		/* Then jump to the condition */
		gen_jump("_l", h.h_name);
		/* Body starts here */
		gen_label("_n", h.h_name);
		break;
	case H_FOR | H_FOOTER:
		gen_jump("_c", h.h_name);
		gen_label("_b", h.h_name);
		break;
	case H_WHILE:
		gen_label("_c", h.h_name);
		if (h.h_data == -1) {
			compile_expression();
			gen_jfalse("_b", h.h_name);
		} else if (h.h_data == 0)
			gen_jump("_b", h.h_name);
		/* And for the truth case just drop into the code */
		break;
	case H_WHILE | H_FOOTER:
		/* A while (0) has no loop branch */
		if (h.h_data != 0)
			gen_jump("_c", h.h_name);
		gen_label("_b", h.h_name);
		break;
	case H_DO:
		gen_label("_t", h.h_name);
		break;
	case H_DO | H_FOOTER:
		gen_jump("_t", h.h_name);
		gen_label("_b", h.h_name);
		break;
	case H_DOWHILE:
		gen_label("_c", h.h_name);
		if (h.h_data == -1) {
			compile_expression();
			gen_jtrue("_t", h.h_name);
		} else if (h.h_data == 1)
			gen_jump("_t", h.h_name);
		/* For while(0) just drop out */
		break;
	case H_DOWHILE | H_FOOTER:
		gen_label("_b", h.h_name);
		break;
	case H_BREAK:
		gen_jump("_b", h.h_name);
		break;
	case H_CONTINUE:
		gen_jump("_c", h.h_name);
		break;
	case H_IF:
		/* The front end tells us 0/1 false, true, or -1 for
		   expression. This will guide the code elimination in the
		   backend, which can throw code unless there are other
		   labels within. We can only eliminate simple stuff this way
		   as we just don't have the memory to spot a goto into a block
		   that is unreachable. In particular it is legal to goto the
		   middle of a block so we must put the branches in */
		if (h.h_data == -1) {
			compile_expression();
			gen_jfalse("_e", h.h_name);
		} else if (h.h_data == 0)
			gen_jump("_e", h.h_name);
		break;
	case H_ELSE:
		gen_jump("_f", h.h_name);
		if (h.h_data != 1)
			gen_label("_e", h.h_name);
		break;
	case H_IF | H_FOOTER:
		/* If we have an else then _f is needed, if not _e is */
		if (h.h_data)
			gen_label("_f", h.h_name);
		else
			gen_label("_e", h.h_name);
		break;
	case H_RETURN:
//              func_ret_used = 1;
		break;
	case H_RETURN | H_FOOTER:
		if (gen_exit("_r", func_ret) == 0)
			func_ret_used = 1;
		break;
	case H_LABEL:
		sprintf(tbuf, "_g%u", h.h_data);
		gen_label(tbuf, h.h_name);
		break;
	case H_GOTO:
		sprintf(tbuf, "_g%u", h.h_data);
		gen_jump(tbuf, h.h_name);
		break;
	case H_SWITCH:
		/* Generate the switch header, expression and table run */
		gen_switch(h.h_name, compile_expression());	/* need the type of it back */
		break;
	case H_CASE:
		gen_case_label(h.h_name, h.h_data);
		break;
	case H_DEFAULT:
		gen_case_label(h.h_name, 0);
		break;
	case H_SWITCH | H_FOOTER:
		gen_label("_b", h.h_data);
		break;
	case H_SWITCHTAB:
		push_area(A_LITERAL);
		gen_switchdata(h.h_name, h.h_data);
		break;
	case H_SWITCHTAB | H_FOOTER:
		pop_area();
		break;
	case H_DATA:
		push_area(A_DATA);
		if (h.h_name >= 0x8000)
			gen_data_label(namestr(h.h_name), h.h_data);
		else
			gen_literal(h.h_name);
		break;
	case H_DATA | H_FOOTER:
		pop_area();
		break;
	case H_BSS:
		push_area(A_BSS);
		if (h.h_name >= 0x8000)
			gen_data_label(namestr(h.h_name), h.h_data);
		else
			gen_literal(h.h_name);
		break;
	case H_BSS | H_FOOTER:
		pop_area();
		break;
	case H_STRING:
		if (h.h_data)
			push_area(A_LITERAL);
		else
			push_area(A_DATA);
		process_literal(h.h_name);
		break;
	case H_STRING | H_FOOTER:
		pop_area();
		break;
	default:
		error("bad hdr");
		break;
	}
}

/* Each data node is a one node tree right now. We ought to trim this down
   to avoid bloating the intermediate file */

void process_data(void)
{
	register struct node *n = load_tree();
	switch (n->op) {
	case T_PAD:
		gen_space(n->value);
		break;
	case T_LABEL:
		gen_text_data(n);
		break;
	case T_NAME:
		gen_name(n);
		break;
	case T_CASELABEL:
		gen_case_data(n->value, n->val2);
		break;
	default:
		gen_value(n->type, n->value);
		break;
	}
	free_node(n);
}

/*
 *	Load the symbol table from the front end
 */

static void load_symbols(const char *path)
{
	uint8_t n[2];
	sym_fd = open(path, O_RDONLY);
	if (sym_fd == -1) {
		perror(path);
		exit(1);
	}
	xread(sym_fd, n, 2);
	max_name = n[0] | (n[1] << 8);
}

static unsigned process_one_block(register uint8_t *h)
{
	if (stack_low())
		error("too complex");
	if (h[0] != '%')
		error("sync");
	/* We write a sequence of records starting %^ for an expression
	   %[ for data blocks and %H for a header. This helps us track any
	   errors and sync screwups when parsing */
	if (h[1] == '^')
		return process_expression();
	else if (h[1] == 'H')
		process_header();
	else if (h[1] == '[')
		process_data();
	else
		error("unknown block");
	return 0;
}

/*
 *	Entry point
 */

int main(int argc, char *argv[])
{
	uint8_t h[2];

	argv0 = argv[0];

	if (argc != 2)
		error("arguments");
	init_name_cache();
	load_symbols(argv[1]);
	init_nodes();

	gen_start();
	while (in(h, 2)) {
		process_one_block(h);
	}
	gen_end();
	return 0;
}
