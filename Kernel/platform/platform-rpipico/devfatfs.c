/*
 *	The FAT32 card as a mounted folder, read only: the kernel side.
 *
 *	There are no inodes on such a card. One in memory is made up from the entry in
 *	the folder, and where the file begins is what tells it from the others. Its
 *	number comes from that as well. Two files can get the same: that matters only
 *	while both are in use, and then the second gets another.
 *
 *	The two sectors of memory are borrowed from the disk cache while it is mounted.
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdbool.h>
#include "devfatfs.h"
#include "fatfs.h"

#ifdef CONFIG_FATFS

static struct fatfs fs;
static uint16_t mode;		/* who may read, from the folder it is mounted on */

/* In i_addr[] of the inode, which is for the blocks of a FUZIX file. The first of
   those is also the number of a device, so it stays 0. */
struct place {
	uint32_t none;
	uint32_t key;
	uint32_t first;
	struct fatfs_pos pos;
	uint8_t closed;		/* only for root, whatever the others are */
};
#define PLACE(ino) ((struct place *)(ino)->c_node.i_addr)

int fatfs_mount(struct mount *m, inoptr where)
{
	uint8_t *a = tmpbuf(), *b = tmpbuf();
	int err = fatimg_mount(&fs.vol, fatimg_card_read, a, fatimg_card_size());

	if (err) {
		tmpfree(a);
		tmpfree(b);
		fs.data = NULL;
		udata.u_error = err == FATIMG_EIO ? EIO : EINVAL;
		return -1;
	}
	fs.data = b;
	fs.data_lba = FATFS_NONE;
	mode = (where->c_node.i_mode & 0444) | 0400;
	/* Only what df and umount look at */
	memset(&m->m_fs, 0, sizeof(m->m_fs));
	m->m_fs.s_mounted = SMOUNTED;
	m->m_fs.s_isize = m->m_fs.s_fsize = 2;
	return 0;
}

void fatfs_umount(void)
{
	tmpfree(fs.vol.buf);
	tmpfree(fs.data);
	fs.data = NULL;
}

static int failed(int r)
{
	/* The card's driver has set this for itself, as for a bad block */
	udata.u_error = r == FATFS_EIO ? EIO : 0;
	return r;
}

static inoptr make(struct fatfs_node *n, bool closed)
{
	inoptr i, ino = NULLINODE;
	uint16_t num = fatfs_number(&fs, n->key);

again:
	for (i = i_tab; i < i_tab + ITABSIZE; i++) {
		if (!i->c_refs)
			ino = i;
		else if (i->c_dev == FATFS_DEV) {
			if (PLACE(i)->key == n->key) {
				i->c_refs++;
				return i;
			}
			if (i->c_num == num) {
				if (++num < 2)
					num = 2;
				goto again;
			}
		}
	}
	if (!ino) {
#ifdef CONFIG_REPORT_FILES
		no_file(1);
#endif
		udata.u_error = ENFILE;
		return NULLINODE;
	}
	memset(ino, 0, sizeof(*ino));
	ino->c_magic = CMAGIC;
	ino->c_dev = FATFS_DEV;
	ino->c_num = num;
	ino->c_super = fs_tab_get(FATFS_DEV) - fs_tab;
	ino->c_flags = CRDONLY;
	ino->c_refs = 1;
	ino->c_node.i_mode = closed ? 0400 : mode;
	if (n->is_dir)		/* who may read it may also go into it */
		ino->c_node.i_mode |= F_DIR | ino->c_node.i_mode >> 2;
	else
		ino->c_node.i_mode |= F_REG;
	ino->c_node.i_nlink = n->is_dir ? 2 : 1;
	ino->c_node.i_size = n->size;
	ino->c_node.i_atime = ino->c_node.i_mtime = ino->c_node.i_ctime = n->time;
	PLACE(ino)->key = n->key;
	PLACE(ino)->first = n->first;
	PLACE(ino)->closed = closed;
	return ino;
}

inoptr fatfs_root(void)
{
	struct fatfs_node n;

	memset(&n, 0, sizeof(n));
	n.first = n.key = fs.vol.root;
	n.size = BLKSIZE;
	n.is_dir = 1;
	return make(&n, false);
}

inoptr fatfs_lookup(inoptr wd, const char *name)
{
	struct place *p = PLACE(wd);
	struct fatfs_node n;
	bool root = p->first == fs.vol.root;

	/* The kernel has seen to .. here */
	if (root && name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
		return fatfs_root();
	if (failed(fatfs_find(&fs, &p->pos, p->first, name, &n)))
		return NULLINODE;
	if (n.is_dir && n.first == fs.vol.root)
		return fatfs_root();
	return make(&n, p->closed || (root && fatfs_private(&n)));
}

static int give(const void *from, uint_fast16_t n)
{
	if (udata.u_sysio)
		memcpy(udata.u_base, from, n);
	else if (uput(from, udata.u_base, n))
		return -1;
	umove(n);
	return 0;
}

/* A FUZIX folder has an entry of 32 bytes for each name, and so has a FAT one. What
   is no name here becomes an empty entry, as after rm. The root has no . and .. */
static void read_dir(inoptr ino)
{
	struct place *p = PLACE(ino);
	struct fatfs_node n;
	struct direct d;
	uint_fast8_t at;
	uint32_t slot;
	bool root = p->first == fs.vol.root;
	int r;

	while (udata.u_count) {
		slot = udata.u_offset / DIR_LEN;
		at = udata.u_offset % DIR_LEN;
		memset(&d, 0, sizeof(d));
		if (root && slot < 2) {
			d.d_ino = ROOTINODE;
			d.d_name[0] = '.';
			if (slot)
				d.d_name[1] = '.';
		} else {
			r = failed(fatfs_entry(&fs, &p->pos, p->first, slot - (root ? 2 : 0), &n));
			if (r >= FATFS_END)
				return;
			if (r == FATFS_OK) {
				d.d_ino = fatfs_number(&fs, n.key);
				memcpy(d.d_name, n.name, strlen(n.name));
			}
		}
		if (give((uint8_t *)&d + at, min(udata.u_count, DIR_LEN - at)))
			return;
	}
}

static void read_file(inoptr ino)
{
	struct place *p = PLACE(ino);
	uint32_t size = ino->c_node.i_size, lba;
	uint_fast16_t at, n;

	/* The disk images and the log do get written, but not by way of here */
	if (p->closed)
		fs.data_lba = FATFS_NONE;
	while (udata.u_count && udata.u_offset < size) {
		at = udata.u_offset % BLKSIZE;
		n = min(udata.u_count, BLKSIZE - at);
		n = min(n, size - udata.u_offset);
		if (fatfs_place(&fs, &p->pos, p->first, udata.u_offset / BLKSIZE, &lba)) {
			failed(FATFS_EIO);	/* it ends too early: damaged */
			return;
		}
		if (n == BLKSIZE) {
			if (fatimg_card_read(lba, udata.u_base)) {
				failed(FATFS_EIO);
				return;
			}
			umove(n);
		} else if (failed(fatfs_load(&fs, lba)) || give(fs.data + at, n))
			return;
	}
}

void fatfs_readi(inoptr ino)
{
	udata.u_done = 0;
	if (getmode(ino) == MODE_R(F_DIR))
		read_dir(ino);
	else
		read_file(ino);
	if (!udata.u_done && udata.u_error)
		udata.u_done = (usize_t)-1;
}
#endif
