/* Run by selftest: a program that does not fit in 64 KB, to see that all of it
 * is loaded and stays as it is. Prints nothing. */
#include <stdlib.h>
#include <unistd.h>

#define WORDS 25000	/* 100 KB in the file */
extern const unsigned long table[WORDS];
asm(".section .rodata\n.balign 4\n.global table\ntable:\n"
	".set n, 0\n.rept 25000\n.word n * 40503 + 7\n.set n, n + 1\n.endr\n.previous");
static unsigned long zero[15000];	/* 60 KB */
/* An address that has to be put right, far into the program */
static const unsigned long *volatile last = &table[WORDS - 1];

int main(int argc, char *argv[])
{
	unsigned long seed = getpid(), *more;
	int i, turn;

	for (i = 0; i < 15000; i++)
		if (zero[i])
			return 1;
	if (*last != (WORDS - 1) * 40503UL + 7)
		return 2;
	more = malloc(40000);
	if (!more)
		return 3;
	for (i = 0; i < 10000; i++)
		more[i] = seed ^ i;
	for (i = 0; i < 15000; i++)
		zero[i] = seed + i;
	/* Others get their turn, and may swap this out */
	for (turn = 0; turn < 40; turn++) {
		for (i = 0; i < WORDS; i++)
			if (table[i] != i * 40503UL + 7)
				return 4;
		for (i = 0; i < 15000; i++)
			if (zero[i] != seed + i)
				return 5;
		for (i = 0; i < 10000; i++)
			if (more[i] != (seed ^ i))
				return 6;
		if (turn % 10 == 0)
			usleep(20000);
	}
	return 0;
}
