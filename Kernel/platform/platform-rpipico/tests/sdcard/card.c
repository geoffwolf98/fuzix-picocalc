/*
 *	Runs the real devsd.c, devsd_discard.c and devsdspi.c against a pretend
 *	SD card that damages bytes on the way, more often at a higher speed.
 *	Nothing that the driver says went well may be wrong.
 *
 *	card SEED LIMIT RATE	damage 1 byte in RATE above LIMIT MHz
 */
#include <stdlib.h>
#include "kernel.h"
#include "printf.h"
#include "blkdev.h"
#include "devsd.h"
#include "hardware/spi.h"

#define SECTORS 4096
static uint8_t store[SECTORS][512], want[SECTORS][512];
struct stub_udata udata;
struct blkparam blk_op;
static blkdev_t blk;
static unsigned hz, limit, rate, crc_on, told_no, damaged, busy, selected;
static uint8_t in[600], out[600];
static unsigned nin, nout, pout, wsector, sdsc;
static enum { COMMAND, TOKEN, DATA } state;

/* Worked out bit by bit, not with the code under test */
static unsigned crc(const uint8_t *p, int n, int bits, unsigned poly)
{
	unsigned c = 0, top = 1u << (bits - 1);
	for (; n--; p++)
		for (int i = 7; i >= 0; i--) {
			unsigned x = !!(c & top) ^ (*p >> i & 1);
			c = c << 1 & (top * 2 - 1);
			if (x) c ^= poly;
		}
	return c;
}

static void say(int c) { out[nout++] = c; }

static void command(void)
{
	uint32_t arg = in[1] << 24 | in[2] << 16 | in[3] << 8 | in[4];
	int cmd = in[0] & 63, i;

	nout = pout = 0;
	for (i = rand() % 3 + 1; i; i--) say(0xFF);
	if ((crc_on || cmd == 0 || cmd == 8) && in[5] != (crc(in, 5, 7, 9) << 1 | 1)) {
		told_no++;
		say(0x08);
		return;
	}
	switch (cmd) {
	case 0: say(1); break;
	case 8: say(1); say(0); say(0); say(1); say(0xAA); break;
	case 55: say(0); break;
	case 41: say(0); break;
	case 58: say(0); say(sdsc ? 0x80 : 0xC0); say(0xFF); say(0x80); say(0); break;
	case 59: crc_on = arg & 1; say(0); break;
	case 9: case 17:
		if (cmd == 17 && sdsc) arg >>= 9;
		if (cmd == 17 && arg >= SECTORS) { say(0x40); break; }
		say(0);
		for (i = rand() % 20; i; i--) say(0xFF);
		say(0xFE);
		i = nout;
		if (cmd == 9) {
			uint8_t csd[16] = { 0x40, 0xE, 0, 0x32, 0x5B, 0x59, 0, 0, SECTORS / 1024 >> 8, SECTORS / 1024 - 1, 0x7F, 0x80, 0xA, 0x40, 0, 1 };
			memcpy(out + nout, csd, 16); nout += 16;
		} else {
			memcpy(out + nout, store[arg], 512); nout += 512;
		}
		cmd = crc(out + i, nout - i, 16, 0x1021);
		say(cmd >> 8); say(cmd & 255);
		break;
	case 24:
		if (sdsc) arg >>= 9;
		if (arg >= SECTORS) { say(0x40); break; }
		say(0); wsector = arg; state = TOKEN; break;
	default: say(4);
	}
}

static int noise(int b)
{
	if (hz <= limit * 1000000 || !rate || rand() % rate)
		return b;
	damaged++;
	return rand() % 4 ? b ^ 1 << rand() % 8 : rand() & 255;
}

/* One byte each way */
static int swap(int b)
{
	int r = 0xFF;

	if (!selected)
		return 0xFF;
	b = noise(b);
	/* After the answer to a write */
	if (busy && pout == nout) {
		busy--;
		return noise(0);
	}
	if (pout < nout)
		r = out[pout++];
	switch (state) {
	case COMMAND:
		if (nin || (b & 0xC0) == 0x40)
			in[nin++] = b;
		if (nin == 6) { nin = 0; command(); }
		break;
	case TOKEN:
		if (b == 0xFE) { state = DATA; nin = 0; }
		break;
	case DATA:
		in[nin++] = b;
		if (nin < 514)
			break;
		nin = nout = pout = 0; state = COMMAND;
		if (crc_on && crc(in, 514, 16, 0x1021)) { told_no++; say(0xEB); break; }
		memcpy(store[wsector], in, 512);
		say(0xE5);
		busy = rand() % 50;
	}
	return noise(r);
}

/* The Pico SDK */
void gpio_put(int pin, bool high) { selected = !high; nin = nout = pout = 0; state = COMMAND; }
int spi_write_blocking(spi_inst_t *s, const uint8_t *p, size_t n) { while (n--) swap(*p++); return 0; }
int spi_read_blocking(spi_inst_t *s, uint8_t c, uint8_t *p, size_t n) { while (n--) *p++ = swap(c); return 0; }
unsigned spi_set_baudrate(spi_inst_t *s, unsigned b) { return hz = b; }

/* The kernel */
static int patience;
timer_t set_timer_duration(uint16_t d) { patience = 5000; return 0; }
uint8_t timer_expired(timer_t t) { return --patience < 0; }
bool esuper(void) { return false; }
blkdev_t *blkdev_alloc(void) { return &blk; }
void blkdev_scan(blkdev_t *b, uint_fast8_t f) { }
bool fatimg_attach(blkdev_t *b) { return true; }
int sdspeed_ioctl(int);

static int transfer(int read, unsigned sector, uint8_t *p)
{
	blk_op.blkdev = &blk;
	blk_op.is_read = read;
	blk_op.lba = sector;
	blk_op.addr = p;
	return blk.transfer();
}

int main(int argc, char *argv[])
{
	unsigned failed = 0, wrong = 0, i, j, speed;
	uint8_t buf[512];

	srand(atoi(argv[1]));
	sdsc = atoi(argv[1]) & 1;
	limit = atoi(argv[2]);
	rate = atoi(argv[3]);
	sd_rawinit();
	devsd_init();
	if (!blk.transfer || blk.drive_lba_count != SECTORS) {
		printf("card not found, or size wrong: %u\n", blk.drive_lba_count);
		return 1;
	}
#ifdef CONFIG_SD_CRC
	if (!crc_on || sdspeed_ioctl(0) != 25 || sdspeed_ioctl(26) != -1 || sdspeed_ioctl(25)) {
		puts("not set up as it should be");
		return 1;
	}
#else
	hz = 25000000;
#endif
	for (i = 0; i < 6000; i++) {
		j = rand() % 300;
		if (rand() & 1) {
			for (int k = 0; k < 512; k++) want[j][k] = rand() >> 8;
			failed += !transfer(0, j, want[j]);
		} else if (!transfer(1, j, buf))
			failed++;
		else
			wrong += !!memcmp(buf, want[j], 512);
	}
	sd_spi_release();
	for (i = 0; i < SECTORS; i++)
		wrong += !!memcmp(store[i], want[i], 512);
	speed = hz / 1000000;
	printf("%u bytes damaged, the card refused %u, %u failed, %u WRONG, ended at %u MHz\n",
		damaged, told_no, failed, wrong, speed);
	return wrong || failed;
}
