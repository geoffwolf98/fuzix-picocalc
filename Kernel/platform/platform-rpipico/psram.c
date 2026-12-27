/*
 * The 8 MB PSRAM on the PicoCalc's mainboard. It is on ordinary pins, so the
 * processor can't use it as memory, but a PIO can copy blocks to and from it.
 *
 * The chip has to refresh itself while it is not selected, so it may not be
 * selected for more than 8 us. That is why a block goes in small pieces, each
 * with interrupts off.
 */
/* Before kernel.h, which gives some names of the SDK another meaning */
#include <pico/stdlib.h>
#include <hardware/pio.h>
#include <hardware/clocks.h>
#include "psram.pio.h"
#include <kernel.h>
#include <printf.h>
#include "picosdk.h"
#include "psram.h"

#define PIN_SIO0 2	/* to 5 */
#define PIN_CS 20
#define PIN_SCK 21	/* has to be the one after CS */

#define PSRAM_PIO pio1
#define SM 0

#define SIZE_KB 8192

/* Commands */
#define FAST_READ 0xEB000000UL
#define WRITE 0x38000000UL
#define RESET_ENABLE 0x66
#define RESET 0x99
#define FOUR_BITS_ON 0x35
#define FOUR_BITS_OFF 0xF5

#define PIECE 16		/* words, 142 clocks */

/* PIO clocks are half of the processor's divided by these. At the last one
   selection is a little over 8 us, at 37 MHz it is 4 */
static const uint8_t dividers[] = { 2, 3, 4, 6 };
/* What patch_wait has to set for 6 clocks, then for one more and one less */
static const uint8_t waits[] = { 4, 5, 3 };

#ifndef PSRAM_TEST		/* tests/psram has its own */
static void put(uint32_t w)
{
	while (PSRAM_PIO->fstat & (1u << (PIO_FSTAT_TXFULL_LSB + SM)));
	PSRAM_PIO->txf[SM] = w;
}

static uint32_t get(void)
{
	while (PSRAM_PIO->fstat & (1u << (PIO_FSTAT_RXEMPTY_LSB + SM)));
	return PSRAM_PIO->rxf[SM];
}
#endif

uint32_t psram_write(uint32_t addr, const uint32_t *from, uint32_t bytes)
{
	const uint32_t *end = from + bytes / 4;
	uint32_t sum = 0;
	int i, n = PIECE;

	while (from < end) {
		irqflags_t irq;
		if (end - from < n)
			n = end - from;
		irq = di();
		put((8 + n * 8 - 1) << 16);
		put(WRITE | addr);
		for (i = 0; i < n; i++) {
			uint32_t w = *from++;
			put(w);
			sum = (sum << 1 | sum >> 31) + w;
		}
		irqrestore(irq);
		addr += n * 4;
	}
	return sum;
}

uint32_t psram_read(uint32_t addr, uint32_t *to, uint32_t bytes)
{
	uint32_t *end = to + bytes / 4;
	uint32_t sum = 0;
	int i, n = PIECE;

	while (to < end) {
		irqflags_t irq;
		if (end - to < n)
			n = end - to;
		irq = di();
		put((8 - 1) << 16 | (n * 8 - 1));
		put(FAST_READ | addr);
		for (i = 0; i < n; i++) {
			uint32_t w = get();
			*to++ = w;
			sum = (sum << 1 | sum >> 31) + w;
		}
		irqrestore(irq);
		addr += n * 4;
	}
	return sum;
}

static uint8_t divider_150, wait_now;	/* what works, 0 if there is none */

static void start_pio(uint_fast8_t divider, uint_fast8_t wait)
{
	pio_sm_config c = psram_program_get_default_config(0);

	pio_sm_set_enabled(PSRAM_PIO, SM, false);
	sm_config_set_out_pins(&c, PIN_SIO0, 4);
	sm_config_set_set_pins(&c, PIN_SIO0, 4);
	sm_config_set_in_pins(&c, PIN_SIO0);
	sm_config_set_sideset_pins(&c, PIN_CS);
	sm_config_set_out_shift(&c, false, true, 32);
	sm_config_set_in_shift(&c, false, true, 32);
	sm_config_set_clkdiv_int_frac(&c, divider, 0);
	pio_sm_init(PSRAM_PIO, SM, 0, &c);
	PSRAM_PIO->instr_mem[psram_offset_patch_wait] =
		(psram_program_instructions[psram_offset_patch_wait] & ~31) | wait;
	pio_sm_set_enabled(PSRAM_PIO, SM, true);
}

/* A command on one line, as the chip starts: a nibble for each bit */
static void command(uint_fast8_t c)
{
	uint32_t w = 0;
	int i;

	for (i = 7; i >= 0; i--)
		w = w << 4 | (c >> i & 1);
	put((8 - 1) << 16);
	put(w);
	sleep_us(10);
}

static void start_chip(uint_fast8_t divider, uint_fast8_t wait)
{
	/* It may still be in four bit mode, as a restart does not cut its power.
	   This leaves part of a word behind, so start the PIO again */
	start_pio(divider, wait);
	put((2 - 1) << 16);
	put((uint32_t)FOUR_BITS_OFF << 24);
	sleep_us(10);
	start_pio(divider, wait);
	command(RESET_ENABLE);
	command(RESET);
	sleep_us(200);
	command(FOUR_BITS_ON);
}

static uint32_t rnd(uint32_t x)
{
	x ^= x << 13;
	x ^= x >> 17;
	return x ^ x << 5;
}

/* Block numbers that differ in one address line each, and the last block */
static uint32_t test_block(int i)
{
	return (i == 0 ? 0 : i == 12 ? SIZE_KB / 4 - 1 : 1u << (i - 1)) * PSRAM_BLOCK;
}

static bool test(uint32_t *buf)
{
	uint32_t *back = buf + PSRAM_BLOCK / 4;
	uint32_t x;
	int round, i, j;

	for (round = 0; round < 4; round++) {
		for (i = 0; i <= 12; i++) {
			x = 0x9E3779B9 * (round * 13 + i + 1);
			for (j = 0; j < PSRAM_BLOCK / 4; j++)
				/* also all lines changing at once */
				buf[j] = round == 0 ? (i & 1 ? 0xF0F0F0F0 : 0x0F0F0F0F) ^ i : (x = rnd(x));
			psram_write(test_block(i), buf, PSRAM_BLOCK);
		}
		for (i = 0; i <= 12; i++) {
			psram_read(test_block(i), back, PSRAM_BLOCK);
			x = 0x9E3779B9 * (round * 13 + i + 1);
			for (j = 0; j < PSRAM_BLOCK / 4; j++)
				if (back[j] != (round == 0 ? (i & 1 ? 0xF0F0F0F0 : 0x0F0F0F0F) ^ i : (x = rnd(x))))
					return false;
		}
	}
	return true;
}

uint32_t psram_init(uint32_t *buf)
{
	uint32_t t, w, r;
	int i, j;

	pio_sm_claim(PSRAM_PIO, SM);	/* or the Wi-Fi driver may take it */
	pio_add_program_at_offset(PSRAM_PIO, &psram_program, 0);
	for (i = PIN_SIO0; i < PIN_SIO0 + 4; i++) {
		pio_gpio_init(PSRAM_PIO, i);
		gpio_set_slew_rate(i, GPIO_SLEW_RATE_FAST);
	}
	/* Not selected, before the pins change over */
	pio_sm_set_pins_with_mask(PSRAM_PIO, SM, 1u << PIN_CS, 3u << PIN_CS);
	pio_sm_set_consecutive_pindirs(PSRAM_PIO, SM, PIN_CS, 2, true);
	pio_gpio_init(PSRAM_PIO, PIN_CS);
	pio_gpio_init(PSRAM_PIO, PIN_SCK);
	gpio_set_slew_rate(PIN_SCK, GPIO_SLEW_RATE_FAST);
	/* The data has long settled when it is read */
	hw_set_bits(&PSRAM_PIO->input_sync_bypass, 15u << PIN_SIO0);

	for (i = 0; i < sizeof(dividers); i++)
		for (j = 0; j < sizeof(waits); j++) {
			start_chip(dividers[i], waits[j]);
			if (test(buf))
				goto found;
		}
	pio_sm_set_enabled(PSRAM_PIO, SM, false);
	kputs("PSRAM: none that works\n");
	return 0;
found:
	divider_150 = dividers[i];
	wait_now = waits[j];
	t = time_us_32();
	for (w = 0; w < 16; w++)
		psram_write(w * PSRAM_BLOCK, buf, PSRAM_BLOCK);
	w = time_us_32() - t;
	t = time_us_32();
	for (r = 0; r < 16; r++)
		psram_read(r * PSRAM_BLOCK, buf, PSRAM_BLOCK);
	r = time_us_32() - t;
	/* 64 kB in w us */
	kprintf("PSRAM: %d kB, %d MHz, wait %d, write %d read %d KB/s\n", SIZE_KB,
		(int)(clock_get_hz(clk_sys) / 2000000 / dividers[i]), waits[j] + 2,
		(int)(64000000 / (w + 1)), (int)(64000000 / (r + 1)));
	return SIZE_KB;
}

bool psram_has(const void *pio, uint_fast8_t sm)
{
	return pio == PSRAM_PIO && sm == SM;
}

/* The first bytes, and some far away */
static uint32_t place(int i)
{
	return i ? (SIZE_KB - 4) * 1024UL : 0;
}

void psram_keep(uint32_t *keep)
{
	int i;

	if (divider_150)
		for (i = 0; i < 2; i++)
			psram_read(place(i), keep + i * PIECE, PIECE * 4);
}

static bool short_test(void)
{
	uint32_t b[PIECE], x = 0x9E3779B9;
	int round, i, j;

	for (round = 0; round < 40; round++)
		for (i = 0; i < 2; i++) {
			uint32_t from = x;
			for (j = 0; j < PIECE; j++)
				b[j] = round & 1 ? (x = rnd(x)) : 0xF0F0F0F0 ^ -(uint32_t)(j & 1);
			psram_write(place(i), b, sizeof(b));
			psram_read(place(i), b, sizeof(b));
			for (j = 0; j < PIECE; j++)
				if (b[j] != (round & 1 ? (from = rnd(from)) : 0xF0F0F0F0 ^ -(uint32_t)(j & 1)))
					return false;
		}
	return true;
}

/* Never faster than what the long test at the start found, so that this can be short */
bool psram_speed(uint_fast8_t mhz, const uint32_t *keep)
{
	uint_fast8_t divider = (divider_150 * mhz + 149) / 150;
	int i, j;

	if (!divider_150)
		return true;
	/* A slow chip would be selected for more than 8 us */
	if (mhz > 150 && PIECE * 9 * 2 * divider > 8 * mhz)
		return false;
	for (j = -1; j < (int)sizeof(waits); j++) {
		start_pio(divider, j < 0 ? wait_now : waits[j]);
		if (short_test())
			break;
	}
	if (j == sizeof(waits))
		return false;
	if (j >= 0)
		wait_now = waits[j];
	for (i = 0; i < 2; i++)
		psram_write(place(i), keep + i * PIECE, PIECE * 4);
	return true;
}
