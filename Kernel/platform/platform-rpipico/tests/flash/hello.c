/* A program with code, constants, data, pointers from each to each, and bss */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *const names[] = { "zero", "one", "two" };
static int number = 41, zero[500];
static int *to_number = &number, *to_zero = zero + 7;
static const char *word = "constant";
static int add(int n) { return n + *to_number; }
static int (*call)(int) = add;
static char letters[] = "ABC";
/* Before its beginning, as a compiler may do */
static char *before = letters - 65;

int main(int argc, char **argv)
{
	int i, sum = 0;
	char *m = malloc(3000);

	for (i = 0; i < 500; i++)
		sum += zero[i];
	*to_zero = 5;
	number++;
	memset(m, 1, 3000);
	printf("%s %s %s %d %d %d %c%c\n", argv[0], argv[argc - 1], names[argc], call(0), zero[7], sum, before[65], before[67]);
	/* Straight from the constants to the kernel */
	write(1, word, 8);
	write(1, "\n", 1);
	if ((unsigned long)main >> 24 == 0x10)
		puts("code in flash");
	return 7;
}
