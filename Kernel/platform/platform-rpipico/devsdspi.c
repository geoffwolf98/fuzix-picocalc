#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <timer.h>
#include <stdbool.h>
#include <stdlib.h>
#include <blkdev.h>
#define _SD_PRIVATE
#include "dev/devsd.h"
#include "picosdk.h"
#include "globals.h"
#include "config.h"
#include "lcdspi.h"
#include <hardware/spi.h>
#include "pico_ioctl.h"
#include "sdspeed.h"

#ifdef CONFIG_RC2040
/* RC2040 board */
/* Pico SPI GPIO connected to SD SPI1 */
#define Pico_SD_SCK 14
#define Pico_SD_TX  15
#define Pico_SD_RX  12
#define Pico_SD_CS  13

//Pico spi0 or spi1 must match GPIO pins used above.
#define Pico_SD_SPI_MOD spi1

#elif defined(CONFIG_MAKER_PI)
// Maker pico board
// https://www.adafruit.com/product/5160
#define Pico_SD_SCK 10
#define Pico_SD_TX  11
#define Pico_SD_RX  12
#define Pico_SD_CS  15

#define Pico_SD_SPI_MOD spi1

#elif defined(CONFIG_PICOCALC)
//#define SD_USE_PIO 1
//picocalc
#ifdef SD_USE_PIO

#define Pico_SD_SCK  2//
#define Pico_SD_TX  3 // MOSI
#define Pico_SD_RX  20 // MISO
#define Pico_SD_CS  6 // SD_CS

#else

#define Pico_SD_SCK 18 //
#define Pico_SD_TX  19 // MOSI
#define Pico_SD_RX  16 // MISO
#define Pico_SD_CS  17 // SD_CS

#endif
#define Pico_SD_SPI_MOD spi0

#endif

#define SLOW_SPEED 250000
#define FAST_SPEED 25000000

/* The clock after the card is set up. sdspeed changes it, and it goes down a
   step by itself if there are errors. */
static uint32_t sd_hz = FAST_SPEED;
static const uint8_t steps[] = { 25, 18, 12, 8, 4, 2, 1 };	/* MHz */
static uint32_t errors;
static uint8_t step_errors;	/* since the last change */

#define STEP_ERRORS 20		/* that many are too many */
#define ROW_ERRORS 2		/* and so are that many for one sector */

void sd_spi_error(uint_fast8_t in_a_row)
{
	uint_fast8_t i;

	errors++;
	step_errors++;
	if (in_a_row % ROW_ERRORS && step_errors < STEP_ERRORS)
		return;
	step_errors = 0;
	for (i = 0; i < sizeof(steps); i++) {
		if (steps[i] * 1000000UL < sd_hz) {
			sd_hz = steps[i] * 1000000UL;
			kprintf("sd: errors, slower now: %d MHz\n", steps[i]);
			sd_spi_clock(true);
			return;
		}
	}
	kputs("sd: errors\n");
}

int sdspeed_ioctl(int what)
{
	if (what == SDSPEED_GET)
		return sd_hz / 1000000UL;
	if (what == SDSPEED_ERRORS)
		return errors > 30000 ? 30000 : errors;
	if (what < 1 || what > steps[0]) {
		udata.u_error = EINVAL;
		return -1;
	}
	if (esuper())
		return -1;
	/* The last write may still be going on */
	sd_spi_release();
	sd_hz = what * 1000000UL;
	step_errors = 0;
	sd_spi_clock(true);
	return 0;
}

void sd_rawinit(void)
{
    //initilase GPIO ports
    gpio_init(Pico_SD_SCK );
    gpio_init(Pico_SD_TX);
    gpio_init(Pico_SD_RX);
    gpio_init(Pico_SD_CS);

    //set GPIO post function
    gpio_set_function(Pico_SD_SCK, GPIO_FUNC_SPI); // SCK
    gpio_set_function(Pico_SD_TX, GPIO_FUNC_SPI);  // TX
    gpio_set_function(Pico_SD_RX, GPIO_FUNC_SPI);  // RX
    gpio_set_function(Pico_SD_CS, GPIO_FUNC_SIO);  // CS
    gpio_set_dir(Pico_SD_CS, true);

    //initalise SPI module

    spi_init(Pico_SD_SPI_MOD, SLOW_SPEED);
    spi_set_format(Pico_SD_SPI_MOD, 8, 0, 0, SPI_MSB_FIRST);
}

void sd_spi_clock(bool go_fast)
{
    spi_set_baudrate(Pico_SD_SPI_MOD,
        go_fast ? sd_hz : SLOW_SPEED);
}

void sd_spi_raise_cs(void)
{
    gpio_put(Pico_SD_CS, true);
    //nop;nop;nop;nop;nop;
    //HW1SwapSPI(0xFF);
}

void sd_spi_lower_cs(void)
{
    gpio_put(Pico_SD_CS, false);
}

void sd_spi_transmit_byte(uint_fast8_t b)
{
    spi_write_blocking(Pico_SD_SPI_MOD, (uint8_t*) &b, 1);
}

uint_fast8_t sd_spi_receive_byte(void)
{
    uint8_t b;
    spi_read_blocking(Pico_SD_SPI_MOD, 0xff, (uint8_t*) &b, 1);
    return b;
}

bool sd_spi_receive_sector(void)
{
    spi_read_blocking(Pico_SD_SPI_MOD, 0xff, (uint8_t*) blk_op.addr, 512);
        return 0;
}

bool sd_spi_transmit_sector(void)
{
    spi_write_blocking(Pico_SD_SPI_MOD,  (uint8_t*) blk_op.addr, 512);
        return 0;
}
