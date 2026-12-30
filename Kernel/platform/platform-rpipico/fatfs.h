#ifndef FATFS_H
#define FATFS_H

/*
 *	The FAT32 card itself, read only: folders, names and files.
 *
 *	fatfs.c has no kernel dependencies, as fatimg.c, so that the tests can use
 *	it. How it looks to the kernel is in devfatfs.c.
 */
#include <stdint.h>
#include "fatimg.h"

#define FATFS_NAME	30	/* a FUZIX name. Of longer ones the middle is left out */
#define FATFS_TAIL	15	/* and so much of the end stays, after a ~ */
#define FATFS_BIGGEST	0x7FFFFFFFUL	/* lseek() goes no further */

struct fatfs {
	struct fatimg_vol vol;	/* its buf is for the table of clusters */
	uint8_t *data;		/* one more sector, for folders and parts of files */
	uint32_t data_lba;	/* which one that is, FATFS_NONE for none */
};
#define FATFS_NONE	0xFFFFFFFFUL

/* Where in a file we were: to go on from there is quick */
struct fatfs_pos {
	uint32_t index;		/* cluster of the file */
	uint32_t cluster;	/* and of the card, 0 if not known */
};

struct fatfs_node {
	uint32_t first;		/* cluster, 0 for an empty file */
	uint32_t key;		/* no other file or folder in use has it */
	uint32_t size;
	uint32_t time;		/* seconds since 1970 */
	uint8_t is_dir;
	char name[FATFS_NAME + 1];
	uint8_t conf;		/* that is in its full name, see fatfs_private() */
};

enum { FATFS_OK, FATFS_EMPTY, FATFS_END, FATFS_EIO };

/* The sector of a file, or of a folder, on the card. FATFS_END after its last one. */
extern int fatfs_place(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		       uint32_t sector, uint32_t *lba);
/* Has it in fs->data */
extern int fatfs_load(struct fatfs *fs, uint32_t lba);
/* Entry number slot of a folder. FATFS_EMPTY: there is nothing in this place */
extern int fatfs_entry(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		       uint32_t slot, struct fatfs_node *n);
/* Look for a name, in any case. FATFS_END if it is not there. */
extern int fatfs_find(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		      const char *name, struct fatfs_node *n);
/* For this folder or file, a number that fits in 16 bits. Not always its own. */
extern uint16_t fatfs_number(struct fatfs *fs, uint32_t key);
/* What is in it is not for everybody: the Wi-Fi password, the disk images */
extern int fatfs_private(const struct fatfs_node *n);

#endif
