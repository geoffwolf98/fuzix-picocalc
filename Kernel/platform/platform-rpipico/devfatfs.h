#ifndef DEVFATFS_H
#define DEVFATFS_H

/*
 *	The FAT32 card as a mounted folder, read only: mount /dev/sd /sd ro
 *
 *	The kernel's own file system code asks here when something is on this device
 *	(CONFIG_FATFS). It is a block device only to have a name: it cannot be opened,
 *	so nothing gets at the bare card.
 */
#define FATFS_DEV	64		/* b 0 64: a drive after the last of MAX_BLKDEV */

extern int fatfs_mount(struct mount *m, inoptr where);
extern void fatfs_umount(void);
extern inoptr fatfs_root(void);
extern inoptr fatfs_lookup(inoptr wd, const char *name);
extern void fatfs_readi(inoptr ino);

/* devfatimg.c: a sector of the card, 0 if it went well */
extern int fatimg_card_read(uint32_t lba, uint8_t *buf);
extern uint32_t fatimg_card_size(void);

#endif
