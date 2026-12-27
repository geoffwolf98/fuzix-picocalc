/*
 * The processor's clock. 150 MHz is what the RP2350 is made for. 200 is more than
 * that, with the same voltage: most chips can, none has to.
 *
 * The flash, the PSRAM, the SD card, the LCD, the keyboard, the serial ports and the
 * Wi-Fi chip all have clocks that are made from this one, so they are set again. The
 * two memories are tested, and if one does not work it goes back.
 */
/* Before kernel.h, which gives some names of the SDK another meaning */
#include <pico/stdlib.h>
#include <hardware/clocks.h>
#include <hardware/pll.h>
#include <hardware/pio.h>
#include <hardware/uart.h>
#include <hardware/spi.h>
#include <hardware/i2c.h>
#include <hardware/structs/qmi.h>
#ifdef CONFIG_WIFI
#include <pico/cyw43_driver.h>
#endif
#include <kernel.h>
#include <printf.h>
#include "picosdk.h"
#include "pico_ioctl.h"
#include "psram.h"
#include "i2ckbd.h"
#include "sdspeed.h"
#include "klog.h"
extern void sd_spi_clock(bool go_fast);
#include "speed.h"

#define NORMAL 150
#define FAST 200
#define LCD_SPI spi1
#define LCD_HZ 25000000

static uint8_t mhz_now = NORMAL;
static uint32_t normal_timing;		/* of the flash, as the loader left it */
static volatile uint8_t wait_wanted, waiting;

/* From here to flash_find() all is in RAM, and nothing in it may use the flash */

void speed_wait_here(void)
{
	uint32_t irq;

	if (!wait_wanted)
		return;
	irq = save_and_disable_interrupts();
	waiting = 1;
	__dmb();
	while (wait_wanted)
		tight_loop_contents();
	waiting = 0;
	restore_interrupts(irq);
}

static void __noinline set_clocks(uint_fast8_t mhz)
{
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
		CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, 48000000);
	/* The serial ports, SD card and LCD hang on clk_peri, which may not go over 150 */
	if (mhz == FAST) {
		pll_init(pll_sys, 1, 1200000000, 3, 2);
		clock_configure_int_divider(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, 200000000, 2);
		clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
			CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 200000000);
	} else {
		pll_init(pll_sys, 1, 1500000000, 5, 2);
		clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
			CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 150000000);
		clock_configure_undivided(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, 150000000);
	}
}

/* The first 16 kB, past the cache */
static uint32_t __noinline flash_sum(void)
{
	const volatile uint32_t *p = (const volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE;
	uint32_t sum = 0;
	int i;

	for (i = 0; i < 4096; i++)
		sum = (sum << 1 | sum >> 31) + p[i];
	return sum;
}

static void __noinline flash_timing(uint32_t t)
{
	qmi_hw->m[0].timing = t;
	__dsb();
	/* It is used from the next transfer on */
	(void)*(const volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE;
	__dsb();
}

/* When to look at what the flash sends: try all, and take the middle of what works.
   Returns which those are, a bit for each */
static uint32_t __noinline flash_find(uint32_t t, uint32_t want)
{
	uint32_t good = 0;
	int i, n = 0, best = 0, at = 0;

	t &= ~QMI_M0_TIMING_RXDELAY_BITS;
	for (i = 0; i < 8; i++) {
		flash_timing(t | i << QMI_M0_TIMING_RXDELAY_LSB);
		if (flash_sum() != want) {
			n = 0;
			continue;
		}
		good |= 1u << i;
		if (++n > best) {
			best = n;
			at = i - n / 2;
		}
	}
	if (best)
		flash_timing(t | at << QMI_M0_TIMING_RXDELAY_LSB);
	return good;
}

/* Up to 100 MHz for the flash, and as long between two transfers as before */
static uint32_t __noinline go_fast(void)
{
	uint32_t want = flash_sum(), good;
	uint32_t t = normal_timing = qmi_hw->m[0].timing;
	uint32_t between = (t & QMI_M0_TIMING_MIN_DESELECT_BITS) >> QMI_M0_TIMING_MIN_DESELECT_LSB;
	uint32_t divider = t & QMI_M0_TIMING_CLKDIV_BITS;

	between = (between * 4 + 2) / 3;
	if (between > 31)
		between = 31;
	if (divider < 2)	/* 0 is 256 */
		divider = divider ? 2 : 0;
	t &= ~(QMI_M0_TIMING_MIN_DESELECT_BITS | QMI_M0_TIMING_CLKDIV_BITS);
	t |= between << QMI_M0_TIMING_MIN_DESELECT_LSB;
	set_clocks(FAST);
	good = flash_find(t | divider, want);
	if (!good && divider)
		good = flash_find(t | (divider + 1), want);
	if (!good) {
		set_clocks(NORMAL);
		flash_timing(normal_timing);
	}
	return good;
}

static void __noinline go_normal(void)
{
	set_clocks(NORMAL);
	flash_timing(normal_timing);
}

/* From here on it may be in the flash again */

static void set_uart(uart_inst_t *u, uint32_t was)
{
	uint32_t d = uart_get_hw(u)->ibrd * 64 + uart_get_hw(u)->fbrd;

	if ((uart_get_hw(u)->cr & UART_UARTCR_UARTEN_BITS) && d)
		uart_set_baudrate(u, 4 * was / d);
}

/* All but the memories */
static void set_others(uint_fast8_t mhz, uint32_t was)
{
	set_uart(uart0, was);
	set_uart(uart1, was);
	i2c_set_baudrate(I2C_KBD_MOD, I2C_KBD_SPEED);
	spi_set_baudrate(LCD_SPI, LCD_HZ);
	sd_spi_clock(true);
#ifdef CONFIG_WIFI
	/* For when it is started, and if it already is: only the PSRAM and the Wi-Fi chip
	   have a PIO */
	uint_fast8_t p, sm, divider = mhz == FAST ? 3 : 2;

	cyw43_set_pio_clkdiv_int_frac8(divider, 0);
	for (p = 0; p < NUM_PIOS; p++)
		for (sm = 0; sm < NUM_PIO_STATE_MACHINES; sm++) {
			PIO pio = pio_get_instance(p);
			if (pio_sm_is_claimed(pio, sm) && !psram_has(pio, sm))
				pio_sm_set_clkdiv_int_frac(pio, sm, divider, 0);
		}
#endif
}

static int change(uint_fast8_t mhz)
{
	uint32_t keep[PSRAM_KEEP], was, t, good = 1;
	irqflags_t irq;
	int r = 0;

	/* The second core may be busy with the network for a while */
	wait_wanted = 1;
	t = time_us_32();
	while (!waiting)
		if (time_us_32() - t > 3000000) {
			wait_wanted = 0;
			return EBUSY;
		}
	irq = di();
	was = clock_get_hz(clk_peri);
	psram_keep(keep);
	if (mhz == FAST)
		good = go_fast();
	else
		go_normal();
	if (!good || !psram_speed(mhz, keep)) {
		r = EIO;
		if (good && mhz == FAST) {
			go_normal();
			mhz = NORMAL;
			psram_speed(mhz, keep);
		}
	}
	if (!r)
		mhz_now = mhz;
	set_others(mhz_now, was);
	wait_wanted = 0;
	__dmb();
	/* Or the next call could find it still waiting */
	while (waiting);
	irqrestore(irq);

	if (r)
		kprintf("speed: %s does not work at %d MHz\n", good ? "PSRAM" : "flash", FAST);
	else {
		t = qmi_hw->m[0].timing;
		kprintf("speed: %d MHz, flash %d MHz, delay %d", mhz_now,
			(int)(mhz_now / (t & QMI_M0_TIMING_CLKDIV_BITS ? t & QMI_M0_TIMING_CLKDIV_BITS : 256)),
			(int)((t & QMI_M0_TIMING_RXDELAY_BITS) >> QMI_M0_TIMING_RXDELAY_LSB));
		if (mhz == FAST)
			kprintf(" of %x", (int)good);
		log_when(time_us_64() / 1000000);
		kputs("\n");
	}
	return r;
}

int speed_ioctl(int mhz)
{
	int e;

	if (mhz == 0)
		return mhz_now;
	if (mhz != NORMAL && mhz != FAST) {
		udata.u_error = EINVAL;
		return -1;
	}
	if (esuper())
		return -1;
	if (mhz != mhz_now && (e = change(mhz)) != 0) {
		udata.u_error = e;
		return -1;
	}
	return mhz_now;
}
