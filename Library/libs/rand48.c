/* The random numbers that POSIX describes to the last bit: X = X * a + c in 48 bits */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static unsigned short x48[3] = { 0x330E, 0xABCD, 0x1234 }, old48[3];
static uint64_t mul = 0x5DEECE66DULL;
static unsigned short add = 0xB;

static uint64_t get(const unsigned short *x)
{
	return x[0] | (uint32_t)x[1] << 16 | (uint64_t)x[2] << 32;
}

static uint64_t next(unsigned short *x)
{
	uint64_t v = (get(x) * mul + add) & 0xFFFFFFFFFFFFULL;

	x[0] = v;
	x[1] = v >> 16;
	x[2] = v >> 32;
	return v;
}

double erand48(unsigned short x[3])
{
	return (double)next(x) / 281474976710656.0;
}

long nrand48(unsigned short x[3])
{
	return next(x) >> 17;
}

long jrand48(unsigned short x[3])
{
	return (int32_t)(next(x) >> 16);
}

double drand48(void)
{
	return erand48(x48);
}

long lrand48(void)
{
	return nrand48(x48);
}

long mrand48(void)
{
	return jrand48(x48);
}

static void constants(void)
{
	mul = 0x5DEECE66DULL;
	add = 0xB;
}

void srand48(long seed)
{
	x48[0] = 0x330E;
	x48[1] = seed;
	x48[2] = seed >> 16;
	constants();
}

unsigned short *seed48(unsigned short s[3])
{
	memcpy(old48, x48, sizeof(old48));
	memcpy(x48, s, sizeof(x48));
	constants();
	return old48;
}

void lcong48(unsigned short p[7])
{
	memcpy(x48, p, sizeof(x48));
	mul = get(p + 3);
	add = p[6];
}
