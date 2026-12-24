/*
 * hdd: a disk in the part of the PSRAM that swap leaves free. It is empty after
 * each start. /etc/rc puts a filesystem on it and mounts that as /tmp.
 *
 * Each sector has a sum, kept in the PSRAM too. What is written is read back.
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <blkdev.h>
#include "psram.h"
#include "ramdisk.h"

#define TRIES 8

static uint32_t first;

static uint32_t sum_place(uint32_t lba)
{
	return first + RAMDISK_SECTORS * BLKSIZE + lba * 4;
}

/* The sum is stored upside down, so that a chip that only gives zeros is
   noticed */
static bool get_sector(uint32_t lba, uint32_t *to)
{
	uint32_t want;

	psram_read(sum_place(lba), &want, 4);
	return psram_read(first + lba * BLKSIZE, to, BLKSIZE) == ~want;
}

static uint_fast8_t ramdisk_transfer(void)
{
	static uint32_t copy[BLKSIZE / 4];
	/* A program can use any address */
	bool odd = (uaddr_t)blk_op.addr & 3;
	uint32_t *p = odd ? copy : (uint32_t *)blk_op.addr;
	uint32_t lba = blk_op.lba;
	uint32_t sum;
	uint_fast8_t i;

	for (i = 0; i < TRIES; i++) {
		if (blk_op.is_read) {
			if (get_sector(lba, p)) {
				if (odd)
					memcpy(blk_op.addr, copy, BLKSIZE);
				return 1;
			}
		} else {
			if (odd)
				memcpy(copy, blk_op.addr, BLKSIZE);
			sum = ~psram_write(first + lba * BLKSIZE, p, BLKSIZE);
			psram_write(sum_place(lba), &sum, 4);
			/* The sum has to be the one of now, not of what was there */
			if (get_sector(lba, copy) &&
					!memcmp(copy, blk_op.addr, BLKSIZE))
				return 1;
		}
		kprintf("hdd: bad sector %d, again\n", (int)lba);
	}
	udata.u_error = EIO;
	return 0;
}

void ramdisk_init(uint32_t base, uint32_t size, uint32_t *buf)
{
	blkdev_t *blk;
	uint32_t at;

	if (size < RAMDISK_SECTORS * (BLKSIZE + 4))
		return;
	blk = blkdev_alloc();
	/* With partitions the letters are others, and /etc/rc would not find it */
	if (!blk || blkdev_minor(blk) != RAMDISK_MINOR)
		return;
	first = base;
	memset(buf, 0, PSRAM_BLOCK);
	for (at = 0; at < RAMDISK_SECTORS * BLKSIZE; at += BLKSIZE)
		psram_write(base + at, buf, BLKSIZE);
	memset(buf, 0xFF, BLKSIZE);
	for (at = 0; at < RAMDISK_SECTORS; at++)
		psram_write(sum_place(at), buf, 4);
	blk->transfer = ramdisk_transfer;
	blk->drive_lba_count = RAMDISK_SECTORS;
	kprintf("hdd: RAM disk, %dKB\n", RAMDISK_SECTORS / 2);
}
