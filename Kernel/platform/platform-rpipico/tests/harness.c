/*
 *	Runs the real fatimg.c, devfatimg.c and blkdev.c against a card image
 *	held in an ordinary file.
 *
 *	harness CARD probe		attach and print what was found
 *	harness CARD read MINOR OUT	copy a device to OUT through blkdev_read
 *	harness CARD write MINOR IN	copy IN to a device through blkdev_write
 *	harness CARD log TEXT COUNT	boot, log TEXT COUNT times, flushing as we go
 *	harness CARD wifi		show the Wi-Fi settings on the card
 *	harness CARD attack		try hard to write outside the devices
 *	harness CARD damage		write with each bit of the map changed in turn
 */
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "kernel.h"
#include "printf.h"
#include "blkdev.h"
/* With its private map, to damage that */
#include "devfatimg.c"
#include <setjmp.h>
#include "klog.h"
#include "wificonf.h"

struct stub_udata udata;
static jmp_buf stopped;
void panic(const char *why)
{
	printf("PANIC %s\n", why);
	longjmp(stopped, 1);
}
static int fd;
static uint8_t tmp[512];
static int partitions;

uint_fast8_t sd_drive = 0xFF;
int sys_read(uint_fast8_t a, uint_fast8_t b, uint_fast8_t c) { used(a + b + c); return -1; }
/* BLKGETSIZE says sizeof(long), which is 4 bytes on the target */
int uput(const void *from, void *to, size_t n) { memcpy(to, from, n == sizeof(long) ? 4 : n); return 0; }
int uget(const void *from, void *to, size_t n) { memcpy(to, from, n); return 0; }
int sys_write(uint_fast8_t a, uint_fast8_t b, uint_fast8_t c) { used(a + b + c); return -1; }
uint16_t ugetw(const void *p) { uint16_t v; memcpy(&v, p, 2); return v; }
uint16_t umove(uint16_t n)
{
	udata.u_offset += n;
	udata.u_base += n;
	return n;
}
void *tmpbuf(void) { return tmp; }
void tmpfree(void *p) { used(p); }
void mbr_parse(uint_fast8_t letter) { used(letter); partitions = 1; }

static uint_fast8_t card_transfer(void)
{
	off_t off = (off_t)blk_op.lba << 9;

	if (blk_op.is_read)
		return pread(fd, blk_op.addr, 512, off) == 512;
	return pwrite(fd, blk_op.addr, 512, off) == 512;
}

static int xfer(int minor, int write, uint16_t block, uint16_t n, uint8_t *p)
{
	udata.u_block = block;
	udata.u_nblock = n;
	udata.u_dptr = p;
	udata.u_error = 0;
	return write ? blkdev_write(minor, 0, 0) : blkdev_read(minor, 0, 0);
}

static uint32_t size_of(int minor)
{
	uint32_t v = 0;
	blkdev_ioctl(minor, BLKGETSIZE, (char *)&v);
	return v;
}

static int copy(int minor, int write, const char *name)
{
	uint8_t buf[8 * 512];
	int f = open(name, write ? O_RDONLY : O_RDWR | O_CREAT | O_TRUNC, 0600);
	uint32_t i, size, n;

	if (f < 0 || blkdev_open(minor, 0))
		return 3;
	size = size_of(minor);
	for (i = 0; i < size && i < 65536; i += n) {
		n = size - i < 8 ? size - i : 8;
		if (write && read(f, buf, n * 512) != (ssize_t)(n * 512))
			return 4;
		if (xfer(minor, write, i, n, buf) != (int)(n * 512))
			return 5;
		if (!write && pwrite(f, buf, n * 512, (off_t)i * 512) != (ssize_t)(n * 512))
			return 6;
	}
	close(f);
	return 0;
}

/* Every minor, every block, and transfers that run off the end */
static int attack(void)
{
	static uint8_t junk[16 * 512];
	int minor;
	uint32_t b, ok = 0, bad = 0;

	memset(junk, 0xA5, sizeof(junk));
	for (minor = 0; minor < 256; minor++) {
		uint32_t size;
		if (blkdev_open(minor, 0))
			continue;
		size = size_of(minor);
		for (b = 0; b < 65536; b++) {
			int r = xfer(minor, 1, b, 1, junk);
			if (r == 512) {
				ok++;
				if (b >= size)
					bad++;
			}
		}
		if (size > 4 && size < 65536 &&
		    xfer(minor, 1, size - 4, 16, junk) != -1)
			bad++;
	}
	printf("attack: %u writes accepted, %u wrong\n", ok, bad);
	return bad != 0;
}

/* A program that writes over the kernel: nothing may reach the card then */
static int damage(void)
{
	static uint8_t junk[512];
	uint8_t *where[] = { (uint8_t *)&image[0], (uint8_t *)&card };
	size_t size[] = { offsetof(struct fatimg_file, extent) +
		image[0].extents * sizeof(struct fatimg_extent), sizeof(card) };
	volatile uint32_t passed = 0, caught = 0;
	volatile size_t k, i;
	volatile int bit;

	memset(junk, 0xA5, sizeof(junk));
	if (blkdev_open(0, 0))
		return 3;
	for (k = 0; k < 2; k++)
		for (i = 0; i < size[k]; i++)
			for (bit = 0; bit < 8; bit++) {
				uint8_t old = where[k][i];

				where[k][i] ^= 1 << bit;
				if (setjmp(stopped))
					caught++;
				else if (xfer(0, 1, 5, 1, junk) == 512)
					passed++;
				where[k][i] = old;
			}
	printf("damage: %u stopped, %u went on\n", caught, passed);
	return 0;
}

int main(int argc, char *argv[])
{
	struct stat st;
	blkdev_t *blk;
	int i;

	if (argc < 3 || (fd = open(argv[1], O_RDWR)) < 0 || fstat(fd, &st))
		return 2;
	/* Never a device, whatever the caller says */
	if (!S_ISREG(st.st_mode)) {
		fputs("not a regular file\n", stderr);
		return 2;
	}
	blk = blkdev_alloc();
	blk->transfer = card_transfer;
	blk->drive_lba_count = st.st_size >> 9;
	if (!fatimg_attach(blk))
		blkdev_scan(blk, 0);

	if (!strcmp(argv[2], "probe")) {
		printf("mode=%s root=%d", partitions ? "partition" : "image",
		       fatimg_root_dev);
		for (i = 0; i < MAX_BLKDEV; i++)
			if (!blkdev_open(i << 4, 0))
				printf(" hd%c=%u", 'a' + i, size_of(i << 4));
		putchar('\n');
		return 0;
	}
	if (!strcmp(argv[2], "tolog")) {	/* what a program writes */
		udata.u_base = (uint8_t *)argv[3];
		udata.u_count = strlen(argv[3]);
		if (klog_sys_write(KLOG_MINOR, 0, 0) != (int)strlen(argv[3]) || klog_sys_write(1, 0, 0) != -1)
			return 8;
		klog_flush();
		return 0;
	}
	if (!strcmp(argv[2], "log")) {
		static uint8_t out[8192];
		const char *p;
		int n, got = 0;
		for (i = 0; i < atoi(argv[4]); i++) {
			for (p = argv[3]; *p; p++)
				klog_putc(*p);
			klog_putc('\n');
			klog_flush();
		}
		/* and read it back as dmesg does */
		udata.u_base = out;
		udata.u_offset = 0;
		do {
			udata.u_count = 255;
			n = klog_sys_read(KLOG_MINOR, 0, 0);
			got += n;
		} while (n > 0);
		printf("DMESG%.*s", got, out);
		return 0;
	}
	if (!strcmp(argv[2], "wifi")) {
		struct wifi_settings s;
		int e = fatimg_wifi_settings(&s);
		for (i = 0; i < 512; i++)
			if (tmp[i])
				return 7;	/* the password was left behind */
		if (e)
			printf("error %d\n", e);
		else
			printf("[%s][%s][%s]\n", s.ssid, s.password, s.country);
		return 0;
	}
	if (!strcmp(argv[2], "ftp")) {
		struct ftp_login f;
		int e = fatimg_ftp_login(&f);
		if (e)
			printf("error %d\n", e);
		else
			printf("[%s][%s]\n", f.user, f.password);
		return 0;
	}
	if (!strcmp(argv[2], "attack"))
		return attack();
	if (!strcmp(argv[2], "damage"))
		return damage();
	return copy(atoi(argv[3]), argv[2][0] == 'w', argv[4]);
}
