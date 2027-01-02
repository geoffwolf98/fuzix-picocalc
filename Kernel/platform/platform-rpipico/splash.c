/*
 *	The picture at the start, and the key for a start without /etc/rc. All of this
 *	runs once, before the interrupts are on, and stays in the flash (see ld/).
 */
#include <kernel.h>
#include <string.h>
#include "picosdk.h"
#include "lcdspi.h"
#include "i2ckbd.h"
#include "splash.h"
#include "splash_data.h"

#define SPLASH_TIME	1500000		/* us */
#define KEY_F2		0x82
#define REG_KEY		0x09

bool splash_no_rc;
static uint32_t since;

extern unsigned char LCDBuffer[];
extern void DefineRegionSPI(int xstart, int ystart, int xend, int yend, int rw);
extern void spi_write_fast(spi_inst_t *spi, const uint8_t *src, size_t len);
extern void spi_finish(spi_inst_t *spi);

void splash_show(void)
{
	const uint8_t *p = splash_data;
	unsigned y = 0, n, x, k;

	while (y < 320) {
		for (n = *p++, x = 0; x < 320; p += 2)
			for (k = 0; k < p[0]; k++, x++)
				memcpy(LCDBuffer + 3 * x, splash_colours[p[1]], 3);
		for (; n; n--, y++) {
			DefineRegionSPI(0, y, 319, y, 1);
			spi_write_fast(Pico_LCD_SPI_MOD, LCDBuffer, 320 * 3);
			spi_finish(Pico_LCD_SPI_MOD);
			lcd_spi_raise_cs();
		}
	}
	since = time_us_32();
}

/* What the keyboard chip has: key << 8 | state, 0 nothing, -1 no answer. It keeps the
   keys from before this kernel started. Takes two gaps, 30 ms */
static int next_key(void)
{
	uint8_t reg = REG_KEY, b[2];

	busy_wait_us(I2C_KBD_GAP);
	if (i2c_write_timeout_us(I2C_KBD_MOD, I2C_KBD_ADDR, &reg, 1, false, 10000) != 1)
		return -1;
	busy_wait_us(I2C_KBD_GAP);
	if (i2c_read_timeout_us(I2C_KBD_MOD, I2C_KBD_ADDR, b, 2, false, 10000) != 2)
		return -1;
	return b[1] << 8 | b[0];
}

void splash_wait(void)
{
	int key, more = 40;

	/* At the end take what is left of it, or it would be typed at the prompt */
	do {
		key = next_key();
		if (key > 0 && key >> 8 == KEY_F2 && (key & 0xFF) != 3)
			splash_no_rc = true;
	} while (time_us_32() - since < SPLASH_TIME || (splash_no_rc && key > 0 && --more));
	lcd_clear();
}
