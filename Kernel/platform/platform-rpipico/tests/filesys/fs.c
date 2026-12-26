/*
 *	Runs the kernel's own file system code on a disk image in an ordinary
 *	file: thousands of random opens, pipes, removes and so on. Then run.sh
 *	checks the image with fsck.
 *
 *	A second image is mounted on a directory, as the RAM disk is on /tmp.
 *
 *	fs IMAGE SEED STEPS IMAGE2
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdarg.h>
#undef strlen
int open(const char *, int, ...);
int pread(int, void *, unsigned, long);
int pwrite(int, const void *, unsigned, long);
int vprintf(const char *, va_list);
int printf(const char *, ...);
int sprintf(char *, const char *, ...);
int puts(const char *);
int atoi(const char *);
int rand(void);
void srand(unsigned);
void exit(int);

uint8_t progbase[USERMEM] __attribute__((aligned(16)));
struct mount fs_tab[NMOUNTS];
struct cinode i_tab[ITABSIZE];
struct oft of_tab[OFTSIZE];
uint16_t root_dev = 0, swap_dev = 0xFFFF;
uint_fast8_t ticks_per_dsecond = 10;
struct sysinfoblk sysinfo;
struct runload loadavg[3];
uint16_t procmem;
static struct p_tab proc;
static int image[2], complaints;

/* The real devio.c, on a disk that is the image */
struct blkbuf bufpool[NBUFS];
static long reads, writes;

static int transfer(int m, int write)
{
	long at = udata.u_block * 512L;
	int n = udata.u_nblock * 512, r;
	r = write ? pwrite(image[m], udata.u_dptr, n, at) : pread(image[m], udata.u_dptr, n, at);
	write ? writes++ : reads++;
	if (r != n) {
		printf("%s failed at block %d\n", write ? "write" : "read", udata.u_block);
		exit(1);
	}
	return n;
}
static int disk_read(uint_fast8_t m, uint_fast8_t raw, uint_fast8_t f) { return transfer(m, 0); }
static int disk_write(uint_fast8_t m, uint_fast8_t raw, uint_fast8_t f) { return transfer(m, 1); }
static int disk_open(uint_fast8_t m, uint16_t f) { return 0; }
/* As the card does. An error here would make rename stop half way. */
static int disk_ioctl(uint_fast8_t m, uarg_t r, char *d) { return 0; }
struct devsw dev_tab[1] = { { disk_open, no_close, disk_read, disk_write, disk_ioctl } };
bool validdev(uint16_t dev) { return dev < 2; }

/* The kernel has nothing to say if all is well */
void kputchar(uint_fast8_t c)
{
	static int middle;
	if (!middle)
		printf("kernel: ");
	middle = c != '\n';
	complaints += !middle;
	printf("%c", c);
}
void fpanic(char *s) { printf("PANIC %s\n", s); exit(1); }

usize_t valaddr(const uint8_t *p, usize_t n, uint_fast8_t w) { return n; }
usize_t valaddr_r(const uint8_t *p, usize_t n) { return n; }
int uget(const void *u, void *k, usize_t n) { memcpy(k, u, n); return 0; }
int uput(const void *k, void *u, usize_t n) { memcpy(u, k, n); return 0; }
int16_t ugetc(const void *u) { return *(const uint8_t *)u; }
uint16_t ugetw(const void *u) { return *(const uint16_t *)u; }
int uputw(uint16_t v, void *u) { *(uint16_t *)u = v; return 0; }
int uputl(uint32_t v, void *u) { *(uint32_t *)u = v; return 0; }
unsigned int uputblk(bufptr b, usize_t o, usize_t n)
{
	memcpy(udata.u_base, b->__bf_data + o, n);
	return 0;
}
unsigned int ugetblk(bufptr b, usize_t o, usize_t n)
{
	memcpy(b->__bf_data + o, udata.u_base, n);
	return 0;
}

static uint32_t clock_;
void rdtime(time_t *t) { t->low = ++clock_; t->high = 0; }
void rdtime32(uint32_t *t) { *t = ++clock_; }
void wakeup(void *p) { }
void psleep(void *p) { printf("would sleep\n"); exit(1); }
extern arg_t _lseek(void), _ftruncate(void), _open(void), _close(void), _unlink(void), _pipe(void), _mkdir(void),
	_rmdir(void), _mknod(void), _rename(void), _link(void), _sync(void), _write(void), _read(void),
	_mknod(void), _mount(void), _umount(void), _chdir(void);

/* Starting a program holds three buffers while it reads the file. Enough of
   these take the 16 bit clock of the buffers past its end. */
static long execs;
static void like_exec(void)
{
	void *t[3];
	int i;
	for (i = 0; i < 3; i++)
		t[i] = tmpbuf();
	for (i = 0; i < 12; i++)
		brelse(bread(rand() & 1, 100 + rand() % 200, 0));
	for (i = 0; i < 3; i++)
		tmpfree(t[i]);
	execs++;
}

static int call(arg_t (*f)(void), uarg_t a, uarg_t b, uarg_t c)
{
	int i, r;
	udata.u_argn = a;
	udata.u_argn1 = b;
	udata.u_argn2 = c;
	udata.u_error = 0;
	r = f();
	for (i = 0; i < NBUFS; i++)
		if (bufpool[i].bf_busy) {
			printf("a block stayed busy\n");
			exit(1);
		}
	return r;
}

#define A(x) ((uarg_t)(x))

/* The first letter of the name in a path */
static char *letter(char *p)
{
	char *r = p;
	for (; *p; p++)
		if (*p == '/')
			r = p + 1;
	return r;
}

/* One big file, against a copy of what it should hold. The blocks after the
   first 18, and after the first 274, are found in other ways. */
#define BIG 300000
static char want[BIG], got[BIG];
static int32_t bigsize;

static void big_failed(const char *what)
{
	printf("big file: %s, size %d\n", what, bigsize);
	exit(1);
}

static void big_file(void)
{
	int fd, i;
	int32_t at, n = rand() % 4;
	fd = call(_open, A("/big"), O_CREAT | O_RDWR | (n == 0 ? O_TRUNC : 0), 0644);
	if (fd < 0)
		big_failed("open");
	if (n == 0)
		bigsize = 0;
	else if (n == 1 && bigsize) {
		/* Whole blocks, as the rest of the last one is not cleared */
		n = rand() % bigsize & ~511;
		if (call(_ftruncate, fd, A(&n), 0))
			big_failed("ftruncate");
		bigsize = n;
	}
	/* Make it longer */
	n = rand() % (rand() & 1 ? BIG : 20000);
	if (n > BIG - bigsize)
		n = BIG - bigsize;
	at = bigsize;
	if (call(_lseek, fd, A(&at), 0) < 0)
		big_failed("lseek");
	for (i = 0; i < n; i++)
		want[at + i] = rand() >> 8;
	if (n && call(_write, fd, A(want + at), n) != n)
		big_failed("write");
	bigsize += n;
	at = 0;
	call(_lseek, fd, A(&at), 0);
	memset(got, 0, BIG);
	if (call(_read, fd, A(got), BIG) != bigsize)
		big_failed("read");
	if (memcmp(want, got, bigsize))
		big_failed("wrong data");
	call(_close, fd, 0, 0);
}

int main(int argc, char *argv[])
{
	static char a[40], b[40], data[3000], back[3000];
	static struct filesys sb;
	static const char *const where[] = { "", "/m", "/m/../m", "/m/.." };
	int i, n, steps = atoi(argv[3]), fd[16], nfd = 0, made = 0;
	int32_t p[2];

	image[0] = open(argv[1], 2);
	image[1] = open(argv[4], 2);
	srand(atoi(argv[2]));
	pread(image[0], &sb, sizeof(sb), 512);
	for (i = 1; i < NMOUNTS; i++)
		fs_tab[i].m_dev = NO_DEVICE;
	fs_tab[0].m_dev = root_dev;
	fs_tab[0].m_fs = sb;
	udata.u_ptab = &proc;
	for (i = 0; i < NBUFS; i++)
		bufpool[i].bf_dev = NO_DEVICE;
	for (i = 0; i < UFTSIZE; i++)
		udata.u_files[i] = NO_FILE;
	udata.u_root = udata.u_cwd = i_open(root_dev, ROOTINODE);
	i_ref(udata.u_cwd);
	if (!udata.u_root) {
		printf("no root\n");
		return 1;
	}
	for (i = 0; i < 3000; i++)
		data[i] = i * 7;
	if (call(_mkdir, A("/m"), 0755, 0) || call(_mknod, A("/dev1"), 0060660, 1) ||
	    call(_mount, A("/dev1"), A("/m"), 0)) {
		printf("cannot mount, error %d\n", udata.u_error);
		return 1;
	}
	complaints = 0;		/* it says what it mounts */
	/* An empty pipe that is open while the kernel looks for free inodes */
	call(_pipe, A(p), 0, 0);
	for (i = 0; i < 160; i++) {
		sprintf(a, "/p%d", i);
		if (i == 120) {
			call(_close, p[0], 0, 0);
			call(_close, p[1], 0, 0);
		}
		n = call(_open, A(a), O_CREAT | O_RDWR, 0644);
		if (n < 0)
			printf("cannot create %s\n", a);
		call(_close, n, 0, 0);
	}
	for (i = 0; i < 160; i++) {
		sprintf(a, "/p%d", i);
		call(_unlink, A(a), 0, 0);
	}
	while (steps-- && complaints < 3) {
		for (i = 0; i < 4; i++)
			like_exec();
		if (steps % 40 == 0)
			big_file();
		/* On one or the other, by way of .. too */
		sprintf(a, "%s/t%d", where[rand() % 4], rand() % 90);
		sprintf(b, "%s/t%d", where[rand() % 4], rand() % 90);
		switch (rand() % 14) {
		case 0: case 1: case 2: case 3:
			if (nfd > 8)
				break;
			n = call(_open, A(a), O_CREAT | O_RDWR | (rand() & 1 ? O_TRUNC : 0), 0644);
			if (n >= 0) {
				made++;
				fd[nfd++] = n;
				if (rand() & 1)
					call(_write, n, A(data), rand() % 3000);
			}
			break;
		case 4: case 5: case 6:
			call(_unlink, A(a), 0, 0);
			break;
		case 7: case 8:
			if (nfd < 8 && call(_pipe, A(p), 0, 0) == 0) {
				fd[nfd++] = p[0];
				fd[nfd++] = p[1];
				/* an empty pipe is a case of its own */
				if (rand() & 1)
					break;
				if (call(_write, p[1], A(data), 700) != 700 ||
				    call(_read, p[0], A(back), 700) != 700 ||
				    memcmp(data, back, 700)) {
					printf("pipe lost data\n");
					return 1;
				}
			}
			break;
		case 9:
			call(_rename, A(a), A(b), 0);
			break;
		case 10:
			call(_link, A(a), A(b), 0);
			break;
		case 11:
			*letter(a) = 'd';
			call(_mkdir, A(a), 0755, 0);
			break;
		case 12:
			*letter(a) = 'd';
			call(_rmdir, A(a), 0, 0);
			break;
		case 13:
			while (nfd && rand() % 4) {
				i = rand() % nfd;
				call(_close, fd[i], 0, 0);
				fd[i] = fd[--nfd];
			}
			break;
		}
	}
	while (nfd)
		call(_close, fd[--nfd], 0, 0);
	/* The number of a device is not a block, for whoever gets the inode next */
	for (i = 0; i < 60; i++) {
		if (call(_mknod, A("/device"), 020666, 0x0405))
			printf("mknod: error %d\n", udata.u_error), complaints++;
		call(_unlink, A("/device"), 0, 0);
		n = call(_open, A("/after"), O_CREAT | O_RDWR, 0644);
		call(_write, n, A("x"), 1);
		call(_close, n, 0, 0);
		call(_unlink, A("/after"), 0, 0);
	}
	/* Without a name, and written by sync() while open: gone after the close? */
	for (i = 0; i < 3; i++) {
		struct dinode d;
		inoptr ino;
		uint16_t num;

		if (i == 0) {		/* as make_socket() does */
			ino = i_open(root_dev, 0);
			ino->c_node.i_mode = 0140777;
			ino->c_node.i_nlink = 0;
			ino->c_node.i_addr[0] = 3;
			ino->c_flags |= CDIRTY;
		} else if (i == 1) {
			call(_pipe, A(p), 0, 0);
			ino = of_tab[udata.u_files[p[0]]].o_inode;
		} else {
			n = call(_open, A("/nameless"), O_CREAT | O_RDWR, 0644);
			ino = of_tab[udata.u_files[n]].o_inode;
			call(_unlink, A("/nameless"), 0, 0);
		}
		num = ino->c_num;
		call(_sync, 0, 0, 0);
		if (i == 0)
			i_deref(ino);
		else if (i == 1) {
			call(_close, p[0], 0, 0);
			call(_close, p[1], 0, 0);
		} else
			call(_close, n, 0, 0);
		call(_sync, 0, 0, 0);
		pread(image[0], &d, sizeof(d), (num / 8 + 2) * 512 + num % 8 * 64);
		if (d.i_mode)
			printf("nameless %d is left on the disk, mode 0%o\n", i, d.i_mode), complaints++;
	}
	/* Different files, although their inode numbers are the same */
	for (i = 0; i < 2; i++) {
		n = call(_open, A(i ? "/m/which" : "/which"), O_CREAT | O_RDWR, 0644);
		call(_write, n, A(i ? "B" : "A"), 1);
		call(_close, n, 0, 0);
	}
	n = call(_rename, A("/which"), A("/m/moved"), 0);
	if (n != -1 || udata.u_error != EXDEV)
		printf("rename to another disk: %d\n", udata.u_error), complaints++;
	call(_chdir, A("/m"), 0, 0);
	n = call(_open, A("../which"), O_RDWR, 0);
	if (n < 0 || call(_read, n, A(back), 1) != 1 || back[0] != 'A')
		printf("wrong file by way of ..\n"), complaints++;
	call(_close, n, 0, 0);
	if (call(_umount, A("/dev1"), 0, 0) != -1 || udata.u_error != EBUSY)
		printf("umount while in use\n"), complaints++;
	call(_chdir, A("/"), 0, 0);
	if (call(_umount, A("/dev1"), 0, 0))
		printf("cannot umount, error %d\n", udata.u_error), complaints++;
	if (call(_open, A("/m/which"), O_RDWR, 0) != -1)
		printf("still there after umount\n"), complaints++;
	for (n = i = 0; i < ITABSIZE; i++)
		n += i_tab[i].c_refs;
	call(_sync, 0, 0, 0);
	if (n != 2)
		printf("%d references left\n", n);
	printf("%d files opened, %d complaints, %ld reads, %ld writes, %ld execs\n", made, complaints, reads, writes, execs);
	return complaints || n != 2;
}
