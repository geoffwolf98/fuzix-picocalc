/* The stack of a program is 4 kB, and it can grow down into what is last in the
   memory before it. That has to be this, see the Makefile. */
#include "stack.h"

char cc_more_stack[CC_STACK] __attribute__((common, aligned(8)));

unsigned stack_low(void)
{
	char here;

	return &here < cc_more_stack + 1500;
}
