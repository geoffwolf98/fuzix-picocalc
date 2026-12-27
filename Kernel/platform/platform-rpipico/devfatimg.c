/*
 *	Map files on a FAT32 card as block devices: the kernel side.
 *
 *	/FUZIX/FUZIX.IMG	root filesystem		hda
 *	/FUZIX/SWAP.IMG		swap (optional)		hdb
 *	/FUZIX/RESCUE.IMG	rescue root (optional)	hdc, read only
 *
 *	/FUZIX/LOG.TXT		kernel log (optional)	not a device, see klog.c
 *
 *	The letters move up by one if CONFIG_PICO_FLASH is on. They do not
 *	depend on which of the files exist.
 *
 *	Once an image card has been found the card itself is not in the block
 *	device table, so nothing in user space can reach outside the images.
 */

#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdbool.h>
#include <blkdev.h>
#include "fatimg.h"
#include "devfatimg.h"
#include "klog.h"
#include "devsd.h"
#ifdef CONFIG_WIFI
#include "wificonf.h"
#endif

#ifdef CONFIG_SD_FATIMG

#define IMG_ROOT	0
#define IMG_SWAP	1
#define IMG_RESCUE	2
#define NUM_IMG		3

static const char *const img_name[NUM_IMG] = {
	"FUZIX   IMG", "SWAP    IMG", "RESCUE  IMG"
};

static const char *const img_title[NUM_IMG] = {
	"FUZIX.IMG", "SWAP.IMG", "RESCUE.IMG"
};

static const char *const img_error[] = {
	"ok", "no FAT32 volume", "not found", "read error", "bad FAT32 volume",
	"size is not a multiple of 512", "damaged cluster chain",
	"too fragmented, copy it again to a freshly formatted card",
	"not a FUZIX filesystem", "has the same space on the card as another file, not used"
};

/* The card. Deliberately private, see above. */
static blkdev_t card;
static struct fatimg_file image[NUM_IMG];
static struct fatimg_file logfile;

uint16_t fatimg_root_dev = FATIMG_DEFAULT_ROOT;

/* What says where on the card we write has to be as it was at the start. If not
   then a program has written over the kernel, and to stop is all that is left:
   anything else could damage the other files on the card. */
static uint32_t card_sum;

static uint32_t sum_of_card(void)
{
	uintptr_t w[3] = { (uintptr_t)card.transfer, card.driver_data,
		card.drive_lba_count };

	return fatimg_sum(1, w, sizeof(w));
}

static bool safe(const struct fatimg_file *f)
{
	return fatimg_intact(f) && card_sum == sum_of_card();
}

/* driver_data of an image device is its index in image[] */
static uint_fast8_t fatimg_transfer(void)
{
	blkdev_t *blk = blk_op.blkdev;
	uint32_t lba = blk_op.lba;
	uint32_t card_lba;
	uint_fast8_t n;

	if (blk->driver_data >= NUM_IMG || !safe(&image[blk->driver_data]))
		panic("a program damaged the map of the card.\nNothing more is written, so the card is safe");
	card_lba = fatimg_translate(&image[blk->driver_data], lba);

	if (!card_lba || (blk->driver_data == IMG_RESCUE && !blk_op.is_read)) {
		udata.u_error = EIO;
		return 0;
	}

	blk_op.blkdev = &card;
	blk_op.lba = card_lba;
	n = card.transfer();
	blk_op.blkdev = blk;
	blk_op.lba = lba;
	return n;
}

/* One sector of LOG.TXT. Can be called after a crash, so do nothing if that
   happened in the middle of a disk transfer. */
bool fatimg_log_io(uint32_t sector, uint8_t *buf, bool is_read)
{
	uint32_t card_lba = safe(&logfile) ? fatimg_translate(&logfile, sector) : 0;
	int error = udata.u_error;
	bool r;

	if (!card_lba || sd_drive != 0xFF)	/* SD_DRIVE_NONE */
		return false;
	blk_op.blkdev = &card;
	blk_op.is_read = is_read;
	blk_op.is_user = false;
	blk_op.addr = buf;
	blk_op.lba = card_lba;
	blk_op.nblock = 1;
	r = card.transfer() != 0;
	udata.u_error = error;
	return r;
}

/* Boot time reads, straight from the card */
static int card_read(uint32_t lba, uint8_t *buf)
{
	if (lba >= card.drive_lba_count)
		return 1;
	blk_op.blkdev = &card;
	blk_op.is_read = true;
	blk_op.is_user = false;
	blk_op.addr = buf;
	blk_op.lba = lba;
	blk_op.nblock = 1;
	return card.transfer() == 0;
}

/* For /sd */
int fatimg_card_read(uint32_t lba, uint8_t *buf)
{
	return card_sum != sum_of_card() || card_read(lba, buf);
}

uint32_t fatimg_card_size(void)
{
	return card.transfer ? card.drive_lba_count : 0;
}

/* Has one of the first n images some of the space of this one? */
static bool taken(const struct fatimg_file *f, uint_fast8_t n)
{
	uint_fast8_t i;

	for (i = 0; i < n; i++)
		if (fatimg_shared(f, &image[i]))
			return true;
	return false;
}

static void check_fats(struct fatimg_vol *vol, struct fatimg_file *f)
{
	if (fatimg_same_fats(vol, f) != FATIMG_OK)
		kputs("CARD: its two file tables do not agree about this file. Copy your files\n"
		      "off the card and check it on a computer (chkdsk) before you go on.\n");
}

static bool attach(blkdev_t *blk, uint8_t *buf)
{
	struct fatimg_vol vol;
	uint32_t dir = 0;
	uint_fast8_t i;
	bool have_root = false;
	int vol_err, err;

	card = *blk;
	card_sum = sum_of_card();

	vol_err = fatimg_mount(&vol, card_read, buf, card.drive_lba_count);
	if (vol_err == FATIMG_OK)
		vol_err = fatimg_find_dir(&vol, "FUZIX      ", &dir);
	err = vol_err;
	if (err == FATIMG_OK) {
		err = fatimg_map(&vol, dir, img_name[IMG_ROOT], &image[0]);
		/* A rescue image on its own still makes an image card */
		if (err == FATIMG_ENOENT)
			err = fatimg_map(&vol, dir, img_name[IMG_RESCUE],
					 &image[0]);
	}
	if (err == FATIMG_ENOFAT || err == FATIMG_ENOENT) {
		kprintf("no FUZIX.IMG (%s), using partitions\n", img_error[err]);
		return false;
	}

	/* From here on it is an image card. If the images turn out to be bad we
	   end up with no root, not with the bare card. */
	if (vol_err)
		kprintf("%s\n", img_error[vol_err]);
	else
		kprintf("FAT32 volume %lx\n",
			(unsigned long)vol.serial);
	if (!vol_err && vol.unclean)
		kputs("CARD: not removed cleanly the last time, or it has errors.\n"
		      "Check it on a computer (chkdsk) when you can.\n");

	for (i = 0; i < NUM_IMG; i++) {
		struct fatimg_file *f = &image[i];
		uint_fast8_t minor;

		if (i != IMG_ROOT)
			blk = blkdev_alloc();
		if (!blk)
			break;
		/* This claims the slot even if there is no such file, so that
		   the device letters stay put. A size of 0 cannot be opened. */
		blk->driver_data = i;
		blk->transfer = fatimg_transfer;
		blk->drive_lba_count = 0;
		if (vol_err)
			continue;

		err = fatimg_map(&vol, dir, img_name[i], f);
		if (err == FATIMG_ENOENT && i != IMG_ROOT)
			continue;
		if (err == FATIMG_OK && taken(f, i)) {
			f->sectors = 0;
			err = FATIMG_ESHARED;
		}

		minor = blkdev_minor(blk);
		kprintf("hd%c: %s: ", 'a' + (minor >> 4), img_title[i]);
		if (err == FATIMG_OK) {
			blk->drive_lba_count = f->sectors;
			kprintf("%uKB, %u extents, ",
				(unsigned int)(f->sectors >> 1), f->extents);
			/* A damaged filesystem stays mapped, so that it can be
			   repaired from the rescue image */
			if (i != IMG_SWAP)
				err = fatimg_check_super(&vol, f);
			if (err == FATIMG_OK && i != IMG_SWAP && !have_root) {
				have_root = true;
				fatimg_root_dev = minor;
				kputs("root, ");
			}
		}
		kprintf("%s\n", img_error[err]);
		check_fats(&vol, f);
	}
	if (!have_root) {
		/* BAD_ROOT_DEV in start.c: stop with "no root" */
		fatimg_root_dev = 0xFFFF;
		kputs("no usable root image\n");
	}
	if (vol_err == FATIMG_OK) {
		err = fatimg_map(&vol, dir, "LOG     TXT", &logfile);
		if (err == FATIMG_OK && taken(&logfile, NUM_IMG)) {
			logfile.sectors = 0;
			err = FATIMG_ESHARED;
		}
		if (err == FATIMG_OK)
			klog_start(logfile.sectors);
		else if (err != FATIMG_ENOENT)
			kprintf("LOG.TXT: %s\n", img_error[err]);
	}
	return true;
}

bool fatimg_attach(blkdev_t *blk)
{
	uint8_t *buf = tmpbuf();
	bool r = attach(blk, buf);

	tmpfree(buf);
	return r;
}

bool fatimg_card_sector(uint32_t lba, uint8_t *buf)
{
	bool ok = card.transfer && card_sum == sum_of_card() && !card_read(lba, buf);

	udata.u_error = 0;
	return ok;
}

#ifdef CONFIG_WIFI
static int settings(struct wifi_settings *s, struct ftp_login *f)
{
	uint8_t *buf = tmpbuf();
	struct fatimg_vol vol;
	uint32_t len;
	int err = fatimg_mount(&vol, card_read, buf, card.drive_lba_count);

	if (err == FATIMG_OK)
		err = fatimg_load_long(&vol, WIFICONF_FILE, &len);
	if (err == FATIMG_OK) {
		if (s)
			err = wificonf_parse((char *)buf, len, s);
		else
			err = ftpconf_parse((char *)buf, len, f);
		err = err ? EINVAL : 0;
	} else
		err = err == FATIMG_ENOENT || err == FATIMG_ENOFAT ? ENOENT : EIO;
	/* The password goes no further than it has to */
	memset(buf, 0, FATIMG_SECTOR);
	tmpfree(buf);
	udata.u_error = 0;
	return err;
}

int fatimg_wifi_settings(struct wifi_settings *s)
{
	return settings(s, NULL);
}

int fatimg_ftp_login(struct ftp_login *f)
{
	return settings(NULL, f);
}
#endif

#endif
