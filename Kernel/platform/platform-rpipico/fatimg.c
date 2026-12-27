/*
 *	Map files on a FAT32 card as block devices: the FAT32 side.
 *
 *	No kernel dependencies, see fatimg.h. The card is only ever read here,
 *	and FAT metadata is never written by anybody, so the worst a crash can
 *	do is damage the filesystem inside an image.
 */

#include <string.h>
#include "fatimg.h"

#define NO_LBA		0xFFFFFFFFUL

#define FAT_MASK	0x0FFFFFFFUL
#define FAT_EOC		0x0FFFFFF8UL	/* this or above is end of chain */

#define DIRENT_SIZE	32
#define ATTR_VOLUME	0x08		/* also set in long name entries */
#define ATTR_DIR	0x10
#define ATTR_LONG	0x0F
#define DIR_MAX_SECTORS	4096		/* FAT limits a directory to 2MB */

#define FUZIX_SMOUNTED	12742		/* SMOUNTED in blk512.h */

static uint16_t get16(const uint8_t *p)
{
	return p[0] | (p[1] << 8);
}

static uint32_t get32(const uint8_t *p)
{
	return get16(p) | ((uint32_t)get16(p + 2) << 16);
}

static int load(struct fatimg_vol *vol, uint32_t lba)
{
	if (vol->buf_lba == lba)
		return FATIMG_OK;
	vol->buf_lba = NO_LBA;
	if (vol->read(lba, vol->buf))
		return FATIMG_EIO;
	vol->buf_lba = lba;
	return FATIMG_OK;
}

static int valid_cluster(struct fatimg_vol *vol, uint32_t cluster)
{
	return cluster >= 2 && cluster - 2 < vol->clusters;
}

static uint32_t cluster_lba(uint32_t data_lba, uint8_t shift, uint32_t cluster)
{
	return data_lba + ((cluster - 2) << shift);
}

/* Follow the chain. The caller must check what comes back. */
static int next_cluster(struct fatimg_vol *vol, uint32_t cluster, uint32_t *next)
{
	int err = load(vol, vol->fat_lba + (cluster >> 7));
	if (err)
		return err;
	*next = get32(vol->buf + ((cluster & 127) << 2)) & FAT_MASK;
	return FATIMG_OK;
}

int fatimg_next_cluster(struct fatimg_vol *vol, uint32_t cluster, uint32_t *next)
{
	return next_cluster(vol, cluster, next);
}

int fatimg_valid_cluster(struct fatimg_vol *vol, uint32_t cluster)
{
	return valid_cluster(vol, cluster);
}

/* Parse the boot sector at start, in a space of size sectors. */
static int parse_bpb(struct fatimg_vol *vol, uint32_t start, uint32_t size)
{
	const uint8_t *b = vol->buf;
	uint32_t reserved, fats, fatsz, total, overhead;
	uint16_t flags;
	uint8_t spc;
	int err = load(vol, start);

	if (err)
		return err;
	if (get16(b + 510) != 0xAA55 || (b[0] != 0xEB && b[0] != 0xE9))
		return FATIMG_ENOFAT;
	/* A FAT32 BPB has no 16 bit FAT size and no fixed root directory */
	if (get16(b + 11) != FATIMG_SECTOR || get16(b + 22) || get16(b + 17))
		return FATIMG_ENOFAT;

	spc = b[13];
	reserved = get16(b + 14);
	fats = b[16];
	total = get32(b + 32);
	fatsz = get32(b + 36);
	flags = get16(b + 40);

	if (!spc || (spc & (spc - 1)) || !reserved || !fats || fats > 2 ||
	    !fatsz || get16(b + 42))
		return FATIMG_EVOLUME;
	if (total > size || fatsz > total / fats)
		return FATIMG_EVOLUME;
	overhead = reserved + fats * fatsz;
	if (overhead >= total)
		return FATIMG_EVOLUME;

	for (vol->spc_shift = 0; (1 << vol->spc_shift) != spc; vol->spc_shift++);
	vol->clusters = (total - overhead) >> vol->spc_shift;
	/* The cluster count is what defines FAT32, and the FAT has to be
	   big enough to describe them all */
	if (vol->clusters < 65525UL)
		return FATIMG_ENOFAT;
	if (vol->clusters > FAT_MASK - 16 || (vol->clusters + 1) >> 7 >= fatsz)
		return FATIMG_EVOLUME;

	vol->fat_lba = start + reserved;
	/* Mirroring can be off, with only one FAT in use */
	if (flags & 0x80) {
		if ((flags & 0x0F) >= fats)
			return FATIMG_EVOLUME;
		vol->fat_lba += (flags & 0x0F) * fatsz;
	}
	vol->data_lba = start + overhead;
	vol->root = get32(b + 44) & FAT_MASK;
	vol->serial = get32(b + 67);
	if (!valid_cluster(vol, vol->root))
		return FATIMG_EVOLUME;
	if (fats == 2 && !(flags & 0x80))
		vol->fat2_lba = vol->fat_lba + fatsz;
	/* Who writes to the card says so first: Linux in the boot sector, Windows
	   in the FAT. It is taken back when the card is removed properly. */
	vol->unclean = b[65] & 3;
	err = load(vol, vol->fat_lba);
	if (err)
		return err;
	if ((get32(b + 4) & 0x0C000000UL) != 0x0C000000UL)
		vol->unclean |= 1;
	return FATIMG_OK;
}

int fatimg_mount(struct fatimg_vol *vol, fatimg_read_t read, uint8_t *buf,
		 uint32_t card_sectors)
{
	uint8_t i;
	int err;

	memset(vol, 0, sizeof(*vol));
	vol->read = read;
	vol->buf = buf;
	vol->buf_lba = NO_LBA;

	err = load(vol, 0);
	if (err)
		return err;
	if (get16(buf + 510) != 0xAA55)
		return FATIMG_ENOFAT;

	/* Look for a partition first: partitioning tools can leave an old
	   boot sector in front of the partition table. */
	for (i = 0; i < 4; i++) {
		const uint8_t *p = buf + 446 + 16 * i;
		uint32_t start = get32(p + 8);
		uint32_t size = get32(p + 12);

		if ((p[0] & 0x7F) || (p[4] != 0x0B && p[4] != 0x0C))
			continue;
		if (!start || start >= card_sectors || size > card_sectors - start)
			return FATIMG_EVOLUME;
		return parse_bpb(vol, start, size);
	}
	/* No partitions, the whole card may be one volume */
	return parse_bpb(vol, 0, card_sectors);
}

static uint8_t lower(uint8_t c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* A long name is in the entries before the short one, last part first, with a
   checksum of the short name. */
struct long_name {
	const char *name;
	uint8_t len;
	uint8_t left;		/* parts still to come, 0xFF if it is another name */
	uint8_t sum;
};

static void long_part(struct long_name *l, const uint8_t *p)
{
	static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
	uint8_t parts = (l->len + 12) / 13;
	uint8_t n = p[0] & 0x3F, i;

	if (p[0] == (parts | 0x40)) {
		l->left = parts;
		l->sum = p[13];
	}
	if (p[0] == 0xE5 || n != l->left || !n || p[13] != l->sum) {
		l->left = 0xFF;
		return;
	}
	for (i = 0; i < 13; i++) {
		uint32_t pos = (n - 1) * 13 + i;
		uint16_t c = get16(p + at[i]);

		if (pos > l->len)
			break;
		if (c > 127 || lower(c) != lower(pos < l->len ? l->name[pos] : 0)) {
			l->left = 0xFF;
			return;
		}
	}
	l->left--;
}

static int long_done(struct long_name *l, const uint8_t *p)
{
	uint8_t sum = 0, i, left = l->left;

	l->left = 0xFF;
	for (i = 0; i < 11; i++)
		sum = (sum << 7 | sum >> 1) + p[i];
	return left == 0 && sum == l->sum;
}

/* Look up name in a directory and copy its entry to ent. Without a name, look
   for the long name. */
static int find(struct fatimg_vol *vol, uint32_t cluster, const char *name,
		struct long_name *l, uint8_t want_dir, uint8_t *ent)
{
	uint32_t seen = 0;
	int err, is_it;

	while (seen < DIR_MAX_SECTORS) {
		uint32_t s;

		if (!valid_cluster(vol, cluster))
			return FATIMG_ECHAIN;
		for (s = 0; s < (1UL << vol->spc_shift); s++, seen++) {
			const uint8_t *p = vol->buf;

			err = load(vol, cluster_lba(vol->data_lba,
					vol->spc_shift, cluster) + s);
			if (err)
				return err;
			for (; p < vol->buf + FATIMG_SECTOR; p += DIRENT_SIZE) {
				if (p[0] == 0)
					return FATIMG_ENOENT;
				/* Deleted entries start 0xE5, so never match */
				if (l && (p[11] & 0x3F) == ATTR_LONG) {
					long_part(l, p);
					continue;
				}
				is_it = l && long_done(l, p);
				if (p[11] & ATTR_VOLUME)
					continue;
				if (!(p[11] & ATTR_DIR) != !want_dir)
					continue;
				if (l ? is_it : memcmp(p, name, 11) == 0) {
					memcpy(ent, p, DIRENT_SIZE);
					return FATIMG_OK;
				}
			}
		}
		err = next_cluster(vol, cluster, &cluster);
		if (err)
			return err;
		if (cluster >= FAT_EOC)
			return FATIMG_ENOENT;
	}
	return FATIMG_ECHAIN;
}

static uint32_t first_cluster(const uint8_t *ent)
{
	return (((uint32_t)get16(ent + 20) << 16) | get16(ent + 26)) & FAT_MASK;
}

int fatimg_find_dir(struct fatimg_vol *vol, const char *name, uint32_t *dir)
{
	uint8_t ent[DIRENT_SIZE];
	int err = find(vol, vol->root, name, NULL, 1, ent);

	if (err == FATIMG_OK)
		*dir = first_cluster(ent);
	return err;
}

int fatimg_load_long(struct fatimg_vol *vol, const char *name, uint32_t *len)
{
	uint8_t ent[DIRENT_SIZE];
	struct long_name l = { name, strlen(name), 0xFF, 0 };
	uint32_t cluster;
	int err = find(vol, vol->root, NULL, &l, 0, ent);

	if (err)
		return err;
	*len = get32(ent + 28);
	if (!*len)
		return FATIMG_ESIZE;
	if (*len > FATIMG_SECTOR)
		*len = FATIMG_SECTOR;
	cluster = first_cluster(ent);
	if (!valid_cluster(vol, cluster))
		return FATIMG_ECHAIN;
	return load(vol, cluster_lba(vol->data_lba, vol->spc_shift, cluster));
}

uint32_t fatimg_sum(uint32_t sum, const void *p, uint32_t bytes)
{
	const uint32_t *w = p;

	for (; bytes >= 4; bytes -= 4)
		sum = (sum ^ *w++) * 16777619UL;
	return sum;
}

static uint32_t map_sum(const struct fatimg_file *f)
{
	uint32_t sum = fatimg_sum(2166136261UL, f->extent,
		f->extents * sizeof(struct fatimg_extent));

	sum = fatimg_sum(sum, &f->sectors, 4);
	sum = fatimg_sum(sum, &f->data_lba, 4);
	return (sum ^ (f->spc_shift << 8 | f->extents)) * 16777619UL;
}

int fatimg_map(struct fatimg_vol *vol, uint32_t dir, const char *name,
	       struct fatimg_file *f)
{
	uint8_t ent[DIRENT_SIZE];
	uint32_t size, count, cluster, prev = 0, i;
	int err;

	memset(f, 0, sizeof(*f));
	err = find(vol, dir, name, NULL, 0, ent);
	if (err)
		return err;

	size = get32(ent + 28);
	if (!size || (size & (FATIMG_SECTOR - 1)))
		return FATIMG_ESIZE;
	size /= FATIMG_SECTOR;
	count = ((size - 1) >> vol->spc_shift) + 1;

	f->data_lba = vol->data_lba;
	f->spc_shift = vol->spc_shift;

	/* Walk exactly as many clusters as the size calls for, then insist on
	   the end of the chain. That also rejects a chain that loops. */
	cluster = first_cluster(ent);
	for (i = 0; i < count; i++) {
		if (!valid_cluster(vol, cluster))
			return FATIMG_ECHAIN;
		if (i == 0 || cluster != prev + 1) {
			if (f->extents == FATIMG_MAX_EXTENTS)
				return FATIMG_EFRAG;
			f->extent[f->extents].index = i;
			f->extent[f->extents].cluster = cluster;
			f->extents++;
		}
		prev = cluster;
		err = next_cluster(vol, cluster, &cluster);
		if (err)
			return err;
	}
	if (cluster < FAT_EOC)
		return FATIMG_ECHAIN;

	/* Only now does the map become usable */
	f->sectors = size;
	f->sum = map_sum(f);
	return FATIMG_OK;
}

int fatimg_intact(const struct fatimg_file *f)
{
	return f->extents <= FATIMG_MAX_EXTENTS && f->sum == map_sum(f);
}

/* The clusters of extent i */
static uint32_t extent_size(const struct fatimg_file *f, uint8_t i)
{
	uint32_t end = i + 1 < f->extents ? f->extent[i + 1].index :
		((f->sectors - 1) >> f->spc_shift) + 1;

	return end - f->extent[i].index;
}

int fatimg_shared(const struct fatimg_file *a, const struct fatimg_file *b)
{
	uint8_t i, j;

	if (!a->sectors || !b->sectors)
		return 0;
	for (i = 0; i < a->extents; i++)
		for (j = 0; j < b->extents; j++) {
			uint32_t x = a->extent[i].cluster, y = b->extent[j].cluster;

			if (x < y + extent_size(b, j) && y < x + extent_size(a, i))
				return 1;
		}
	return 0;
}

int fatimg_same_fats(struct fatimg_vol *vol, struct fatimg_file *f)
{
	uint32_t first = vol->fat_lba, next, n, want;
	uint8_t i;
	int err = FATIMG_OK;

	if (!vol->fat2_lba || !f->sectors)
		return FATIMG_OK;
	vol->fat_lba = vol->fat2_lba;
	for (i = 0; i < f->extents && !err; i++) {
		uint32_t size = extent_size(f, i), c = f->extent[i].cluster;

		for (n = 1; n <= size && !err; n++, c++) {
			err = next_cluster(vol, c, &next);
			want = n < size ? c + 1 : i + 1 < f->extents ?
				f->extent[i + 1].cluster : FAT_EOC;
			if (!err && (want == FAT_EOC ? next < FAT_EOC : next != want))
				err = FATIMG_ECHAIN;
		}
	}
	vol->fat_lba = first;
	return err;
}

uint32_t fatimg_translate(struct fatimg_file *f, uint32_t lba)
{
	uint32_t index;
	uint8_t i;

	if (lba >= f->sectors)
		return 0;

	index = lba >> f->spc_shift;
	i = f->last;
	if (i >= f->extents || index < f->extent[i].index)
		i = 0;
	while (i + 1 < f->extents && index >= f->extent[i + 1].index)
		i++;
	f->last = i;

	return cluster_lba(f->data_lba, f->spc_shift,
			   f->extent[i].cluster + (index - f->extent[i].index))
		+ (lba & ((1UL << f->spc_shift) - 1));
}

int fatimg_check_super(struct fatimg_vol *vol, struct fatimg_file *f)
{
	uint32_t lba = fatimg_translate(f, 1);
	uint16_t isize, fsize;
	int err;

	if (!lba)
		return FATIMG_ESUPER;
	err = load(vol, lba);
	if (err)
		return err;
	/* s_mounted, s_isize and s_fsize in struct filesys */
	isize = get16(vol->buf + 2);
	fsize = get16(vol->buf + 4);
	if (get16(vol->buf) != FUZIX_SMOUNTED || isize >= fsize ||
	    fsize > f->sectors)
		return FATIMG_ESUPER;
	return FATIMG_OK;
}
