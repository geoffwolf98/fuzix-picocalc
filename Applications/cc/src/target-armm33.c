/*
 *	The Cortex-M33 for the first pass: int, long and pointers have 32 bits.
 *	Everything has the size and alignment that GCC gives it, so that programs
 *	can use the library and its structs.
 */
#include "compiler.h"

unsigned target_ptr = UINT;

static unsigned char sizetab[16] = {
	1, 2, 4, 8,		/* char, short, long, longlong */
	1, 2, 4, 8,		/* unsigned forms */
	4, 8, 0, 0,		/* float, double, void */
	0, 0, 0, 0
};

unsigned target_sizeof(unsigned t)
{
	unsigned s;

	if (PTR(t))
		return 4;
	s = sizetab[t >= FLOAT ? 8 + (t - FLOAT >> 4 & 7) : (t >> 4 & 3) + (t & UNSIGNED ? 4 : 0)];
	if (s == 0) {
		error("cannot size type");
		s = 1;
	}
	return s;
}

unsigned target_alignof(unsigned t, unsigned storage)
{
	if (storage == S_ARGUMENT)
		return target_argsize(t);
	if (!IS_SIMPLE(t))
		return type_alignof(t);
	if (PTR(t) || t >= VOID)
		return 4;
	return target_sizeof(t);
}

unsigned target_argsize(unsigned t)
{
	return !PTR(t) && (t == DOUBLE || (t & ~UNSIGNED) == CLONGLONG) ? 8 : 4;
}

unsigned target_ptr_arith(unsigned t) { return CINT; }
unsigned target_scale_ptr(unsigned t, unsigned scale) { return scale; }
unsigned target_ptroff_to_byte(unsigned t) { return 1; }

struct node *target_struct_ref(struct node *n, unsigned type, unsigned off)
{
	n->type = PTRTO + type;
	n = tree(T_PLUS, n, make_constant(off, UINT));
	n->type = type;
	return n;
}

unsigned target_remove_cast(struct node *l, struct node *r) { return 1; }
unsigned target_type_remap(unsigned type) { return type; }
unsigned target_register(unsigned type, unsigned storage) { return 0; }
void target_reginit(void) { }
