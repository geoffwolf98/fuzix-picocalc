#ifndef FATIMG_H
#define FATIMG_H

/*
 *	Map files on a FAT32 card as block devices.
 *
 *	fatimg.c is plain C with no kernel dependencies, so that the same file
 *	can be compiled into the host tests (see tests/). It only ever reads.
 *	The kernel side lives in devfatimg.c.
 */

#include <stdint.h>

#define FATIMG_SECTOR		512
#define FATIMG_MAX_EXTENTS	64

/* Read one card sector into buf. Returns 0 on success. */
typedef int (*fatimg_read_t)(uint32_t lba, uint8_t *buf);

enum {
	FATIMG_OK = 0,
	/* These two mean "this is not an image card" */
	FATIMG_ENOFAT,		/* no FAT32 volume */
	FATIMG_ENOENT,		/* no such file or directory */
	/* Everything else means "found something, but it is not safe to use" */
	FATIMG_EIO,		/* card read error */
	FATIMG_EVOLUME,		/* FAT32 volume is inconsistent */
	FATIMG_ESIZE,		/* file empty or not a multiple of 512 bytes */
	FATIMG_ECHAIN,		/* cluster chain is damaged */
	FATIMG_EFRAG,		/* file has too many fragments */
	FATIMG_ESUPER,		/* not a FUZIX filesystem */
	FATIMG_ESHARED,		/* two of our files have the same space */
};

struct fatimg_vol {
	fatimg_read_t read;
	uint8_t *buf;		/* one sector of workspace, only used at boot */
	uint32_t buf_lba;	/* card sector held in buf */
	uint32_t fat_lba;	/* first sector of the active FAT */
	uint32_t data_lba;	/* first sector of cluster 2 */
	uint32_t clusters;	/* valid clusters are 2 .. clusters + 1 */
	uint32_t root;		/* first cluster of the root directory */
	uint32_t serial;	/* volume serial number */
	uint32_t fat2_lba;	/* the other copy of the FAT, 0 if there is none */
	uint8_t spc_shift;	/* log2 of sectors per cluster */
	uint8_t unclean;	/* not removed cleanly, or known to have errors */
};

struct fatimg_extent {
	uint32_t index;		/* position in the file, in clusters */
	uint32_t cluster;	/* first cluster on the card */
};

struct fatimg_file {
	uint32_t sectors;	/* file size, 0 if not mapped */
	uint32_t data_lba;
	uint8_t spc_shift;
	uint8_t extents;
	uint8_t last;		/* extent used by the last translation */
	uint32_t sum;		/* of all of this but last, see fatimg_intact */
	struct fatimg_extent extent[FATIMG_MAX_EXTENTS];
};

/* buf must stay valid for as long as vol is used. card_sectors is the size of
   the whole card. */
int fatimg_mount(struct fatimg_vol *vol, fatimg_read_t read, uint8_t *buf,
		 uint32_t card_sectors);

/* Find a directory in the root directory. name is in 8.3 directory format:
   11 characters, upper case, space padded. */
int fatimg_find_dir(struct fatimg_vol *vol, const char *name, uint32_t *dir);

/* Find a file in the root directory by its long name (ASCII, any case) and load
   its first sector into the volume's buf. len is how much of that is the file. */
int fatimg_load_long(struct fatimg_vol *vol, const char *name, uint32_t *len);

/* Find a file in directory dir and build its map. On any error the map is left
   empty, so that every translation through it fails. */
int fatimg_map(struct fatimg_vol *vol, uint32_t dir, const char *name,
	       struct fatimg_file *f);

/* Check that a mapped file holds a FUZIX filesystem that fits inside it. */
int fatimg_check_super(struct fatimg_vol *vol, struct fatimg_file *f);

/* File sector to card sector. Returns 0 if the sector is outside the file:
   card sector 0 is never part of a file. This is the one choke point through
   which every image access goes. */
uint32_t fatimg_translate(struct fatimg_file *f, uint32_t lba);

/* There is no memory protection, so a program can write over a map. Is it still
   as fatimg_map made it? To be asked before each transfer. */
int fatimg_intact(const struct fatimg_file *f);

/* For fatfs.c. What comes back from the first has to be checked: it is the end from
   FATIMG_LAST on */
#define FATIMG_LAST	0x0FFFFFF8UL
int fatimg_next_cluster(struct fatimg_vol *vol, uint32_t cluster, uint32_t *next);
int fatimg_valid_cluster(struct fatimg_vol *vol, uint32_t cluster);

/* Do two mapped files have a cluster in common? */
int fatimg_shared(const struct fatimg_file *a, const struct fatimg_file *b);

/* Does the other copy of the FAT say the same about this file? */
int fatimg_same_fats(struct fatimg_vol *vol, struct fatimg_file *f);

/* FNV-1a, on words */
uint32_t fatimg_sum(uint32_t sum, const void *p, uint32_t bytes);

#endif
