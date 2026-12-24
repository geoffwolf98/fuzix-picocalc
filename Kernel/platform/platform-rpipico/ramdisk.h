#ifndef RAMDISK_H
#define RAMDISK_H

/* /etc/rc makes a filesystem of this size on it, change both. With a sum for
   each sector it takes 3387 kB. */
#define RAMDISK_SECTORS 6720
#define RAMDISK_MINOR 48		/* hdd */

/* base and size, in bytes, are the part of the PSRAM it can have. buf is room
   for a block. */
extern void ramdisk_init(uint32_t base, uint32_t size, uint32_t *buf);

#endif
