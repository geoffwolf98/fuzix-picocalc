/*
 *	cardcheck: look for damage in the FAT32 file system of the SD card, above
 *	all for files that share space with FUZIX. Only reads.
 *
 *	A bit for each cluster says that a file has it. If memory is too short for
 *	all of the bits then the card is done in parts, each with a pass of its own.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"
#include "../fatimg.h"

#define FATS	8		/* sectors of the FAT kept */
#define DEPTH	24		/* folders in folders */
#define OURS	160		/* pieces that our own files are in */
#define END	0x0FFFFFF8UL
#define BAD	0x0FFFFFF7UL

static struct fatimg_vol vol;
static uint8_t boot[512];
static uint8_t fat[FATS][512];
static uint32_t fat_at[FATS];
static uint8_t dir[512];
static uint32_t dir_at;

static uint8_t *bits;
static uint32_t low, high;	/* the clusters of this pass */
static int pass;

static struct { uint32_t from, to; } ours[OURS];
static int pieces;

static char path[256];
static uint32_t above[DEPTH];
static uint32_t files, folders, faults, danger, lost, differ;

#ifdef HOST
static int dev;
static int card_read(uint32_t lba, uint8_t *buf)
{
	return pread(dev, buf, 512, (off_t)lba * 512) != 512;
}
#else
static int dev;
static int card_read(uint32_t lba, uint8_t *buf)
{
	static struct card_sector s;

	s.lba = lba;
	if (ioctl(dev, PICOIOC_CARD_SECTOR, &s))
		return 1;
	memcpy(buf, s.data, 512);
	return 0;
}
#endif

static void fail(const char *why)
{
	fprintf(stderr, "cardcheck: %s\n", why);
	exit(2);
}

static uint32_t get32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t next(uint32_t c)
{
	uint32_t s = c >> 7;
	uint8_t i = s % FATS;

	if (fat_at[i] != s + 1) {
		fat_at[i] = 0;
		if (card_read(vol.fat_lba + s, fat[i]))
			fail("cannot read the card");
		fat_at[i] = s + 1;
	}
	return get32(fat[i] + (c & 127) * 4) & 0x0FFFFFFFUL;
}

static int valid(uint32_t c)
{
	return c >= 2 && c < vol.clusters + 2;
}

/* The same fault can be seen in each pass */
static void fault(const char *what)
{
	if (pass)
		return;
	printf("%s: %s\n", path, what);
	faults++;
}

static int is_ours(uint32_t c)
{
	int i;

	for (i = 0; i < pieces; i++)
		if (c >= ours[i].from && c <= ours[i].to)
			return 1;
	return 0;
}

static void add_ours(uint32_t c)
{
	if (pieces && ours[pieces - 1].to + 1 == c)
		ours[pieces - 1].to = c;
	else if (pieces == OURS)
		fail("FUZIX's files are in too many pieces");
	else {
		ours[pieces].from = ours[pieces].to = c;
		pieces++;
	}
}

/* Follow a file or folder. want is its size in clusters, 0 if it is a folder.
   Returns 0 if a folder should not be looked into. */
static int chain(uint32_t c, uint32_t want, int mine)
{
	uint32_t n = 0;
	uint8_t shared = 0;

	for (;;) {
		if (!valid(c)) {
			fault("its list of clusters is damaged");
			return 0;
		}
		/* Our own are found first, and have been compared by the kernel */
		if (mine && !pass)
			add_ours(c);
		else if (!mine && !(shared & 1) && is_ours(c)) {
			shared |= 1;
			if (!pass) {
				printf("%s: HAS SPACE THAT BELONGS TO FUZIX\n", path);
				danger++;
			}
		}
		if (c >= low && c < high) {
			uint8_t *p = bits + ((c - low) >> 3), b = 1 << ((c - low) & 7);

			if ((*p & b) && !shared) {
				shared |= 2;
				printf("%s: shares space with another file\n", path);
				if (mine)
					danger++;
				else
					faults++;
				/* A folder that is there twice, or goes in circles */
				if (!want)
					return 0;
			}
			*p |= b;
		}
		n++;
		c = next(c);
		if (c >= END)
			break;
		if (n == (want ? want : 65536UL)) {
			fault("has more clusters than its size needs");
			return 0;
		}
	}
	if (n < want)
		fault("is cut short: fewer clusters than its size needs");
	return !shared;
}

static uint8_t *entry(uint32_t cluster, uint32_t i)
{
	uint32_t lba = vol.data_lba + ((cluster - 2) << vol.spc_shift) + (i >> 4);

	if (dir_at != lba) {
		dir_at = 0;
		if (card_read(lba, dir))
			fail("cannot read the card");
		dir_at = lba;
	}
	return dir + (i & 15) * 32;
}

/* The short name goes to the end of the path */
static void short_name(const uint8_t *e, char *p)
{
	int i;

	for (i = 0; i < 11; i++) {
		if (i == 8 && e[8] != ' ')
			*p++ = '.';
		if (e[i] != ' ')
			*p++ = e[i] > ' ' && e[i] < 127 ? e[i] : '?';
	}
	*p = 0;
}

/* Long names come in front of the entry, last part first */
static void long_part(const uint8_t *e, char *name)
{
	int at = ((e[0] & 0x1F) - 1) * 13, i, k;

	if (at < 0 || at > 260 - 13)
		return;
	if (e[0] & 0x40)
		name[at + 13] = 0;
	for (i = 0; i < 13; i++) {
		k = i < 5 ? 1 + 2 * i : i < 11 ? 4 + 2 * i : 6 + 2 * i;
		name[at + i] = e[k + 1] || e[k] > 126 ? (e[k] == 0xFF ? 0 : '?') : e[k];
	}
}

/* only: 1 is /FUZIX and nothing else, 0 is all but that */
static void walk(uint32_t first, int depth, int mine, int only)
{
	static char name[261];
	uint32_t cluster = first, i = 0, c, size, per = 16UL << vol.spc_shift;
	int end = strlen(path), folder, d;
	uint8_t *e;

	name[0] = 0;
	above[depth] = first;
	for (;; i++) {
		if (i == per) {
			i = 0;
			cluster = next(cluster);
			if (!valid(cluster))
				return;
		}
		e = entry(cluster, i);
		if (e[0] == 0)
			return;
		if (e[0] == 0xE5) {
			name[0] = 0;
			continue;
		}
		if ((e[11] & 0x3F) == 0x0F) {
			long_part(e, name);
			continue;
		}
		folder = e[11] & 0x10;
		if ((e[11] & 0x08) || e[0] == '.' ||
		    (depth == 0 && only != (folder && !memcmp(e, "FUZIX      ", 11)))) {
			name[0] = 0;
			continue;
		}
		if (end + 2 + (name[0] ? strlen(name) : 12) < sizeof(path)) {
			path[end] = '/';
			if (name[0])
				strcpy(path + end + 1, name);
			else
				short_name(e, path + end + 1);
		}
		name[0] = 0;
		c = e[26] | e[27] << 8 | (uint32_t)(e[20] | (e[21] & 0x0F) << 8) << 16;
		size = get32(e + 28);
		if (!pass) {
			if (folder)
				folders++;
			else
				files++;
		}
		if (folder) {
			for (d = 0; d <= depth && above[d] != c; d++)
				;
			if (d <= depth)
				fault("this folder is inside itself");
			else if (chain(c, 0, mine)) {
				if (depth + 1 < DEPTH)
					walk(c, depth + 1, mine, only);
				else
					fault("too deep, not looked into");
			}
		} else if (size)
			chain(c, ((size - 1) >> (9 + vol.spc_shift)) + 1, mine);
		else if (c)
			fault("is empty but has clusters");
		path[end] = 0;
	}
}

/* Clusters that are taken but in no file, and the second copy of the FAT */
static void whole_fat(void)
{
	static uint8_t second[512];
	uint32_t c, v;

	for (c = low; c < high; c++) {
		if (c == low || !(c & 127)) {
			next(c);	/* now it is in the memory */
			if (vol.fat2_lba) {
				if (card_read(vol.fat2_lba + (c >> 7), second))
					fail("cannot read the card");
				/* The first two entries are flags */
				v = c >> 7 ? 0 : 8;
				if (memcmp(fat[(c >> 7) % FATS] + v, second + v, 512 - v))
					differ++;
			}
		}
		v = next(c);
		if (c > 1 && v && v != BAD && !(bits[(c - low) >> 3] & 1 << ((c - low) & 7)))
			lost++;
	}
}

int main(int argc, char *argv[])
{
	uint32_t all, part, kb;
	int err;

#ifdef HOST
	dev = open(argv[1], O_RDONLY);
	part = argc > 2 ? atol(argv[2]) : 0;
#else
	dev = open("/dev/sys", O_RDONLY);
	part = 0;
	if (argc > 1) {
		fputs("usage: cardcheck\n", stderr);
		return 2;
	}
	if (getuid())
		fail("only for root");
#endif
	if (dev == -1)
		fail("cannot open the card");
	err = fatimg_mount(&vol, card_read, boot, 0xFFFFFFFFUL);
	if (err == FATIMG_EIO)
		fail("cannot read the card");
	if (err)
		fail("no FAT32 file system that makes sense");
	kb = vol.clusters >> 1 << vol.spc_shift;
	printf("FAT32, %lu MB. This only looks, it changes nothing\n", (unsigned long)(kb >> 10));
	fflush(stdout);

	/* Whole bytes, and at the least 4 KB */
	all = (vol.clusters + 9) >> 3;
	if (!part || part > all)
		part = all;
	while (!(bits = malloc(part))) {
		if (part <= 4096)
			fail("not enough memory");
		part = (part >> 1) + 1;
	}
	for (low = 0; low < vol.clusters + 2; low = high, pass++) {
		high = low + (part << 3);
		if (high > vol.clusters + 2)
			high = vol.clusters + 2;
		memset(bits, 0, part);
		path[0] = 0;
		walk(vol.root, 0, 1, 1);
		strcpy(path, "/");
		chain(vol.root, 0, 0);
		path[0] = 0;
		walk(vol.root, 0, 0, 0);
		whole_fat();
	}

	printf("%lu files in %lu folders\n", (unsigned long)files, (unsigned long)folders);
	if (vol.unclean)
		puts("The card is marked as not removed cleanly, or as having errors");
	if (differ)
		printf("Its two file tables differ in %lu places\n", (unsigned long)differ);
	if (lost)
		printf("%lu KB are taken but belong to no file: wasted, but no danger\n",
			(unsigned long)lost << vol.spc_shift >> 1);
	if (danger)
		puts("DANGER: writing to those files damages FUZIX, and the other way round.\n"
		     "Copy what you need off the card, format it, and copy it back");
	else if (faults || differ)
		puts("Check the card on a computer (chkdsk). FUZIX's own space is not shared");
	else
		puts("No file shares its space with another. FUZIX's own files are fine");
	return danger || faults || differ;
}
