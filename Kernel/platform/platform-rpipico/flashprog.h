#ifndef FLASHPROG_H
#define FLASHPROG_H

#include <stdint.h>

/* Programs that run from the flash. flashprogs.py puts this behind the kernel in
   the .uf2 file, and has the same numbers. FLASH_PROGS leaves room for the
   kernel to grow. */
#define FLASH_PROGS	0x10070000
#define FLASH_PROGS_END	0x10400000
#define FLASH_DIR_MAGIC	0x31504c46	/* FLP1 */
#define FLASH_PROGS_MAX	64

struct flash_dir {
	uint32_t magic;
	uint32_t size;		/* of all of it, in bytes */
	uint32_t sum;		/* of all words after this one */
	uint32_t progload;	/* where the data goes, as in this kernel */
	uint32_t count;
};

struct flash_prog {
	uint8_t id[8];		/* 7 bytes from the header of its file, and its stack in KB */
	char name[16];
	uint32_t text, text_size;
	uint32_t data, data_size;	/* what the memory starts with, in the flash */
	uint32_t data_at;	/* where it goes, from PROGLOAD */
	uint32_t top;		/* the end of the bss, from PROGLOAD */
	uint32_t entry;
};

/* In the ELF header of a program that is meant to be in the flash */
#define FLASH_ID_AT	9
#define FLASH_ID_SIZE	7
#define FLASH_STACK(p)	((uint32_t)(p)->id[FLASH_ID_SIZE] << 10)

/* What has to be left for arguments and data, or it runs from the flash after all */
#define FAST_ROOM	(16 * 1024)

#endif
