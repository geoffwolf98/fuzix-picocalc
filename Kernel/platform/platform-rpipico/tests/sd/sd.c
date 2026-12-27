/*
 *	The kernel's own code with a FAT32 card mounted on /sd: lists all that is on
 *	it, with a checksum of each file, for run.py to compare. The card is opened
 *	read only, and what would write to it has to be refused.
 *
 *	sd IMAGE CARD MODE [quiet]	MODE of the folder it is mounted on
 */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <userstructs.h>
#include <stdarg.h>
#undef strlen
int open(const char *, int, ...);
int pread64(int, void *, unsigned, long long);
int pwrite(int, const void *, unsigned, long);
long long lseek64(int, long long, int);
int vprintf(const char *, va_list);
int printf(const char *, ...);
int sprintf(char *, const char *, ...);
int strcmp(const char *, const char *);
long strtol(const char *, char **, int);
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
struct blkbuf bufpool[NBUFS];
static struct p_tab proc;
static int image, card, quiet, bad;
static uint32_t card_size, reads;

static int transfer(int m, int write)
{
	int n = udata.u_nblock * 512;

	if (m) {
		printf("BAD: the bare card was used\n");
		exit(1);
	}
	if ((write ? pwrite(image, udata.u_dptr, n, udata.u_block * 512L) :
		pread64(image, udata.u_dptr, n, udata.u_block * 512LL)) != n)
		exit(1);
	return n;
}
static int disk_read(uint_fast8_t m, uint_fast8_t raw, uint_fast8_t f) { return transfer(m, 0); }
static int disk_write(uint_fast8_t m, uint_fast8_t raw, uint_fast8_t f) { return transfer(m, 1); }
static int disk_open(uint_fast8_t m, uint16_t f) { if (!m) return 0; udata.u_error = ENODEV; return -1; }
static int disk_ioctl(uint_fast8_t m, uarg_t r, char *d) { return 0; }
struct devsw dev_tab[1] = { { disk_open, no_close, disk_read, disk_write, disk_ioctl } };
bool validdev(uint16_t dev) { return dev < 256; }

int fatimg_card_read(uint32_t lba, uint8_t *b)
{
	if (lba >= card_size)
		return 1;
	/* A folder may be read once for each entry with a name, and no more */
	if (++reads > 3000000) {
		printf("BAD: it goes on for ever\n");
		exit(1);
	}
	return pread64(card, b, 512, lba * 512LL) != 512;
}
uint32_t fatimg_card_size(void) { return card_size; }

void kputchar(uint_fast8_t c) { printf("%c", c); }
void fpanic(char *s) { printf("PANIC %s\n", s); exit(1); }
usize_t valaddr(const uint8_t *p, usize_t n, uint_fast8_t w) { return n; }
usize_t valaddr_r(const uint8_t *p, usize_t n) { return n; }
int uget(const void *u, void *k, usize_t n) { memcpy(k, u, n); return 0; }
int uput(const void *k, void *u, usize_t n) { memcpy(u, k, n); return 0; }
int16_t ugetc(const void *u) { return *(const uint8_t *)u; }
uint16_t ugetw(const void *u) { return *(const uint16_t *)u; }
int uputw(uint16_t v, void *u) { *(uint16_t *)u = v; return 0; }
int uputl(uint32_t v, void *u) { *(uint32_t *)u = v; return 0; }
unsigned int uputblk(bufptr b, usize_t o, usize_t n) { memcpy(udata.u_base, b->__bf_data + o, n); return 0; }
unsigned int ugetblk(bufptr b, usize_t o, usize_t n) { memcpy(b->__bf_data + o, udata.u_base, n); return 0; }
static uint32_t clock_;
void rdtime(time_t *t) { t->low = ++clock_; t->high = 0; }
void rdtime32(uint32_t *t) { *t = ++clock_; }
void wakeup(void *p) { }
void psleep(void *p) { printf("would sleep\n"); exit(1); }
extern arg_t _lseek(void), _open(void), _close(void), _unlink(void), _mkdir(void), _rmdir(void), _mknod(void),
	_rename(void), _link(void), _sync(void), _write(void), _read(void), _mount(void), _umount(void), _chdir(void),
	_chmod(void), _chown(void), _utime(void), _stat(void), _statfs(void), _getdirent(void), _access(void);

static int call(arg_t (*f)(void), uarg_t a, uarg_t b, uarg_t c)
{
	udata.u_argn = a;
	udata.u_argn1 = b;
	udata.u_argn2 = c;
	udata.u_error = 0;
	return f();
}
#define A(x) ((uarg_t)(x))

static int busy(void)
{
	int i, n = 0;
	for (i = 0; i < NBUFS; i++)
		n += !!bufpool[i].bf_busy;
	return n;
}

static int inuse(void)
{
	int i, n = 0;
	for (i = 0; i < ITABSIZE; i++)
		n += i_tab[i].c_refs;
	return n;
}

static void ok(int yes, const char *what)
{
	if (yes)
		return;
	printf("BAD: %s (error %d)\n", what, udata.u_error);
	bad = 1;
}

static uint32_t sum_of(const char *path, uint32_t size)
{
	static uint8_t b[1300];
	uint32_t sum = 0, all = 0;
	/* Pieces that begin and end anywhere, and whole sectors */
	static const int piece[] = { 512, 1300, 1, 700, 1024, 511 };
	int fd = call(_open, A(path), O_RDONLY, 0), n, i, k = 0;

	if (fd < 0)
		return 0;
	while ((n = call(_read, fd, A(b), piece[k++ % 6])) > 0)
		for (i = 0, all += n; i < n; i++)
			sum = sum * 31 + b[i];
	if (n < 0 || all != size)
		sum = 0xBAD;
	/* And back to somewhere before */
	if (size > 5000) {
		off_t at = size / 3;
		uint8_t one[4];
		ok(quiet || call(_lseek, fd, A(&at), 0) == 0 && call(_read, fd, A(one), 4) == 4, "back");
		ok(quiet || call(_read, fd, A(b), 700) > 0, "and on");
	}
	call(_close, fd, 0, 0);
	return sum;
}

static int depth, files;

static void walk(char *path)
{
	struct direct d[16];
	struct _uzistat st;
	char *end = path + strlen(path);
	int fd = call(_open, A(path), O_RDONLY, 0), n, i, count = 0;

	if (fd < 0) {
		if (!quiet)
			printf("closed %s\n", path);
		return;
	}
	while ((n = call(_read, fd, A(d), sizeof(d))) > 0)
		for (i = 0; i < n / 32; i++) {
			if (!d[i].d_name[0] || !strcmp((char *)d[i].d_name, ".") || !strcmp((char *)d[i].d_name, ".."))
				continue;
			if (++files > 3000 || strlen(path) > 300 || depth > 9)
				break;
			sprintf(end, "/%.30s", d[i].d_name);
			if (call(_stat, A(path), A(&st), 0)) {
				if (!quiet)
					printf("BAD: stat %s\n", path), bad = 1;
				*end = 0;
				continue;
			}
			ok(quiet || st.st_ino == d[i].d_ino, "number in the folder");
			if ((st.st_mode & F_MASK) == F_DIR) {
				if (!quiet)
					printf("d %o %s\n", st.st_mode & 0777, path);
				depth++;
				walk(path);
				depth--;
			} else if (quiet && st.st_size > 2000000)
				;
			else {
				uint32_t s = sum_of(path, st.st_size);
				if (!quiet)
					printf("f %o %u %u %08x %s\n", st.st_mode & 0777, (unsigned)st.st_size, (unsigned)st.st_mtime, s, path);
			}
			*end = 0;
		}
	ok(quiet || n == 0, "end of a folder");
	call(_close, fd, 0, 0);
	ok(busy() == 2, "blocks in use");
}

int main(int argc, char *argv[])
{
	static char path[600];
	char b[600];
	uint32_t before;
	int mode = strtol(argv[3], NULL, 8), fd, i;

	quiet = argc > 4;
	image = open(argv[1], 2);
	card = open(argv[2], 0100000);	/* O_LARGEFILE */
	card_size = lseek64(card, 0, 2) / 512;
	for (i = 0; i < NMOUNTS; i++) fs_tab[i].m_dev = NO_DEVICE;
	for (i = 0; i < NBUFS; i++) bufpool[i].bf_dev = NO_DEVICE;
	udata.u_ptab = &proc;
	memset(udata.u_files, NO_FILE, sizeof(udata.u_files));
	if (!fmount(0, NULLINODE, 0)) return 1;
	udata.u_root = i_open(0, ROOTINODE);
	udata.u_cwd = i_ref(udata.u_root);
	call(_mkdir, A("/sd"), 0777, 0); call(_chmod, A("/sd"), mode, 0);
	call(_mknod, A("/card"), F_BDEV | 0600, 64);
	ok(call(_open, A("/card"), O_RDONLY, 0) < 0 && udata.u_error == ENODEV, "the bare card is closed");
	before = inuse();
	if (call(_mount, A("/card"), A("/sd"), 0)) {
		if (!quiet) printf("BAD: mount, error %d\n", udata.u_error);
		ok(busy() == 0 && inuse() == before, "left over after no mount");
		return quiet ? bad : 1;
	}
	ok(call(_mount, A("/card"), A("/sd"), 0) < 0, "twice");
	ok(call(_statfs, A("/sd"), A(b), 0) == 0, "statfs");
	strcpy(path, "/sd");
	walk(path);
	if (!quiet) {
		/* As a user who is not root */
		udata.u_euid = udata.u_ptab->p_uid = 100; udata.u_egid = 100;
		printf("user\n");
		walk(path);
		udata.u_euid = udata.u_ptab->p_uid = 0; udata.u_egid = 0;
#define NO(f, a, b, c, w) ok(call(f, A(a), A(b), A(c)) < 0 && udata.u_error == EROFS, w)
		NO(_open, "/sd/README.TXT", O_RDWR, 0, "open to write");
		NO(_open, "/sd/README.TXT", O_WRONLY | O_TRUNC, 0, "truncate");
		NO(_open, "/sd/new", O_WRONLY | O_CREAT, 0666, "a new file");
		NO(_unlink, "/sd/README.TXT", 0, 0, "rm");
		NO(_mkdir, "/sd/newdir", 0777, 0, "mkdir");
		ok(call(_rmdir, A("/sd/empty"), 0, 0) < 0, "rmdir");
		NO(_mknod, "/sd/dev", F_BDEV | 0600, 0, "mknod");
		NO(_rename, "/sd/README.TXT", "/sd/other", 0, "mv");
		NO(_chmod, "/sd/README.TXT", 0777, 0, "chmod");
		NO(_chown, "/sd/README.TXT", 5, 5, "chown");
		NO(_umount, "/card", 128, 0, "remount");
		ok(call(_link, A("/sd/README.TXT"), A("/ln"), 0) < 0, "link");
		ok(call(_link, A("/card"), A("/sd/ln"), 0) < 0, "link to it");
		ok(call(_open, A("/sd/nothing"), O_RDONLY, 0) < 0 && udata.u_error == ENOENT, "not there");
		ok(call(_open, A("/sd/README.TXT/x"), O_RDONLY, 0) < 0 && udata.u_error == ENOTDIR, "not a folder");
		ok((fd = call(_open, A("/sd/readme.txt"), O_RDONLY, 0)) >= 0, "any case");
		ok(call(_write, fd, A(b), 5) < 0, "write"); 
		ok(call(_umount, A("/card"), 0, 0) < 0 && udata.u_error == EBUSY, "umount while in use");
		call(_close, fd, 0, 0);
		/* Up and out again */
		ok(call(_chdir, A("/sd/deep/er"), 0, 0) == 0 && call(_open, A("../../../sd/../card"), O_RDONLY, 0) < 0 && udata.u_error == ENODEV, "..");
		{
			struct _uzistat x, y;
			call(_stat, A(".."), A(&x), 0); call(_stat, A("/sd/deep"), A(&y), 0);
			ok(x.st_ino == y.st_ino && x.st_dev == y.st_dev && x.st_ino, "the same from below");
			call(_stat, A("../.."), A(&x), 0); call(_stat, A("/sd"), A(&y), 0);
			ok(x.st_ino == y.st_ino && x.st_dev == y.st_dev && x.st_ino == 1, "the root from below");
		}
		call(_chdir, A("/"), 0, 0);
	}
	ok(busy() == 2 && inuse() == before + 1, "something stayed open");
	ok(call(_umount, A("/card"), 0, 0) == 0, "umount");
	ok(busy() == 0 && inuse() == before, "left over");
	call(_sync, 0, 0, 0);
	if (!quiet)
		printf("done\n");
	return bad;
}
