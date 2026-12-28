/* The stack starts at __bss_end, the Makefile says how large it is */
#include "stack.h"

extern char __bss_end[];

unsigned stack_low(void)
{
	char here;

	return &here < __bss_end + 1500;
}
