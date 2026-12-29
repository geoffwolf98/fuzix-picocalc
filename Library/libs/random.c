/* random() has to give 31 bits, rand() here has only 15. An xorshift generator (George
 * Marsaglia, 2003): each number but 0 comes once until it starts again */
#include <stdlib.h>
#include <stdint.h>

static uint32_t state = 1;

static uint32_t next(uint32_t x)
{
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return x;
}

long random(void)
{
	state = next(state);
	/* The low bits of it are the weakest */
	return state >> 1;
}

void srandom(unsigned int seed)
{
	uint8_t i;

	state = seed ^ 0x9E3779B9UL;
	if (state == 0)
		state = 1;
	/* Seeds that are close, like the time, must not give numbers that are close */
	for (i = 0; i < 8; i++)
		state = next(state);
}

int rand_r(unsigned int *seed)
{
	uint32_t x = *seed ? *seed : 1;

	*seed = x = next(x);
	return (x >> 16) & RAND_MAX;
}
