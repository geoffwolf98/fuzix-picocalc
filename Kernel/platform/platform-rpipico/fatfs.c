/*
 *	The FAT32 card itself, read only. See fatfs.h.
 *
 *	The card can be damaged, or made to look so. Nothing on it is believed: each
 *	cluster is checked, and no loop goes on for longer than a FAT allows.
 */
#include <string.h>
#include "fatfs.h"

#define ENTRY		32
#define ATTR_VOLUME	0x08
#define ATTR_DIR	0x10
#define ATTR_LONG	0x0F
#define MOST_SLOTS	65536UL		/* a FAT limits a folder to 2 MB */

static uint16_t get16(const uint8_t *p)
{
	return p[0] | p[1] << 8;
}

static uint8_t lower(uint8_t c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

int fatfs_load(struct fatfs *fs, uint32_t lba)
{
	if (fs->data_lba == lba)
		return FATFS_OK;
	fs->data_lba = FATFS_NONE;
	if (fs->vol.read(lba, fs->data))
		return FATFS_EIO;
	fs->data_lba = lba;
	return FATFS_OK;
}

int fatfs_place(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		uint32_t sector, uint32_t *lba)
{
	uint32_t index = sector >> fs->vol.spc_shift, next;

	if (!pos->cluster || index < pos->index) {
		pos->index = 0;
		pos->cluster = first;
	}
	if (!fatimg_valid_cluster(&fs->vol, pos->cluster)) {
		pos->cluster = 0;
		return FATFS_EIO;
	}
	while (pos->index < index) {
		if (fatimg_next_cluster(&fs->vol, pos->cluster, &next))
			return FATFS_EIO;
		if (next >= FATIMG_LAST)
			return FATFS_END;
		if (!fatimg_valid_cluster(&fs->vol, next))
			return FATFS_EIO;
		pos->cluster = next;
		pos->index++;
	}
	*lba = fs->vol.data_lba + ((pos->cluster - 2) << fs->vol.spc_shift) +
		(sector & ((1UL << fs->vol.spc_shift) - 1));
	return FATFS_OK;
}

static int slot_at(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		   uint32_t slot, const uint8_t **p)
{
	uint32_t lba;
	int r;

	if (slot >= MOST_SLOTS)
		return FATFS_END;
	r = fatfs_place(fs, pos, first, slot / (FATIMG_SECTOR / ENTRY), &lba);
	if (!r)
		r = fatfs_load(fs, lba);
	*p = fs->data + slot % (FATIMG_SECTOR / ENTRY) * ENTRY;
	return r;
}

/* What a name here can have. There is no room for more than one byte each, and what
   is in a damaged entry must not look like a path. */
static char letter(uint16_t c)
{
	return c < 32 || c > 126 || c == '/' ? '_' : c;
}

/* 8 + 3 letters. Windows keeps a name in small letters in two bits */
static void short_name(const uint8_t *e, char *name)
{
	int i, n = 0, end;

	for (end = 8; end && e[end - 1] == ' '; end--);
	for (i = 0; i < end; i++)
		name[n++] = letter(e[12] & 0x08 ? lower(e[i]) : e[i]);
	for (end = 11; end > 8 && e[end - 1] == ' '; end--);
	if (end > 8)
		name[n++] = '.';
	for (i = 8; i < end; i++)
		name[n++] = letter(e[12] & 0x10 ? lower(e[i]) : e[i]);
	name[n] = 0;
}

/* The long name is in the entries before the short one, its first part nearest, with
   a checksum of the short one. Returns 0 if there is none: another system can have
   changed the short one and left the rest. If it is too long the end stays, as that
   tells what kind of file it is, and which one of many that begin the same. */
static int long_name(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		     uint32_t slot, uint8_t sum, struct fatfs_node *f)
{
	static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
	const uint8_t *p;
	int part, i, n = 0, ended = 0;
	char tail[FATFS_TAIL], *name = f->name;
	uint32_t last = 0;
	uint16_t c;

	for (part = 1; part <= 20 && slot; part++) {
		if (slot_at(fs, pos, first, --slot, &p))
			return 0;
		if ((p[11] & 0x3F) != ATTR_LONG || (p[0] & 0xBF) != part || p[13] != sum || ended)
			return 0;
		for (i = 0; i < 13 && !ended; i++) {
			c = get16(p + at[i]);
			if (!c)
				ended = 1;
			else {
				if (n < FATFS_NAME)
					name[n] = letter(c);
				tail[n++ % FATFS_TAIL] = letter(c);
				last = last << 8 | (uint8_t)lower(letter(c));
				if (last == ('c' << 24 | 'o' << 16 | 'n' << 8 | 'f'))
					f->conf = 1;
			}
		}
		if (p[0] & 0x40) {
			if (n > FATFS_NAME) {
				name += FATFS_NAME - FATFS_TAIL;
				name[-1] = '~';
				for (i = 0; i < FATFS_TAIL; i++)
					name[i] = tail[(n + i) % FATFS_TAIL];
				name[FATFS_TAIL] = 0;
			} else
				name[n] = 0;
			return n;
		}
	}
	return 0;
}

static uint32_t unix_time(uint16_t date, uint16_t time)
{
	static const uint16_t before[12] = {
		0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	uint32_t y = date >> 9, m = date >> 5 & 15, d = date & 31, days;

	if (m < 1 || m > 12 || !d)
		return 0;
	/* 1980 is a leap year, and so is each fourth one up to 2099 */
	days = 3652 + y * 365 + (y + 3) / 4 + before[m - 1] + d - 1;
	if (m > 2 && !(y & 3))
		days++;
	return days * 86400UL + (time >> 11) * 3600UL + (time >> 5 & 63) * 60 +
		(time & 31) * 2;
}

int fatfs_entry(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
		uint32_t slot, struct fatfs_node *n)
{
	uint8_t e[ENTRY], sum = 0;
	const uint8_t *p;
	int i, r = slot_at(fs, pos, first, slot, &p);

	if (r)
		return r;
	if (!p[0])
		return FATFS_END;
	if (p[0] == 0xE5 || (p[11] & ATTR_VOLUME))
		return FATFS_EMPTY;
	memcpy(e, p, ENTRY);
	n->is_dir = !!(e[11] & ATTR_DIR);
	n->conf = 0;
	n->first = ((uint32_t)get16(e + 20) << 16 | get16(e + 26)) & 0x0FFFFFFFUL;
	n->size = get16(e + 28) | (uint32_t)get16(e + 30) << 16;
	if (n->size > FATFS_BIGGEST)
		n->size = FATFS_BIGGEST;
	n->time = unix_time(get16(e + 24), get16(e + 22));
	if (e[0] == '.') {
		/* Only the first two of a folder: this one and the one above */
		if (slot > 1 || !n->is_dir || memcmp(e, slot ? "..         " : ".          ", 11))
			return FATFS_EMPTY;
		strcpy(n->name, slot ? ".." : ".");
		if (!n->first)
			n->first = fs->vol.root;
	} else {
		for (i = 0; i < 11; i++)
			sum = (sum << 7 | sum >> 1) + e[i];
		if (!long_name(fs, pos, first, slot, sum, n))
			short_name(e, n->name);
		if (n->name[0] == '.' && (!n->name[1] || (n->name[1] == '.' && !n->name[2])))
			n->name[0] = '_';
	}
	if (n->is_dir)
		n->size = (uint32_t)FATIMG_SECTOR << fs->vol.spc_shift;
	/* An empty file has no cluster, but its entry has a place */
	n->key = n->first;
	if (!n->is_dir && (!n->first || !n->size)) {
		if (fatfs_place(fs, pos, first, slot / 16, &n->key))
			return FATFS_EIO;
		n->key = 0x80000000UL | n->key << 4 | (slot & 15);
	}
	return FATFS_OK;
}

static int same(const char *a, const char *b)
{
	while (*a && lower(*a) == lower(*b))
		a++, b++;
	return !*a && !*b;
}

int fatfs_find(struct fatfs *fs, struct fatfs_pos *pos, uint32_t first,
	       const char *name, struct fatfs_node *n)
{
	uint32_t slot;
	int r;

	for (slot = 0; (r = fatfs_entry(fs, pos, first, slot, n)) < FATFS_END; slot++)
		if (r == FATFS_OK && same(n->name, name))
			return FATFS_OK;
	return r;
}

uint16_t fatfs_number(struct fatfs *fs, uint32_t key)
{
	uint16_t n;

	if (key == fs->vol.root)
		return 1;
	n = key * 2654435761UL >> 16;
	return n < 2 ? n + 2 : n;
}

int fatfs_private(const struct fatfs_node *n)
{
	const char *p = n->name;

	if (n->is_dir)
		return same(p, "FUZIX");
	if (n->conf)
		return 1;
	for (; *p; p++)
		if (lower(p[0]) == 'c' && lower(p[1]) == 'o' && lower(p[2]) == 'n' && lower(p[3]) == 'f')
			return 1;
	return 0;
}
