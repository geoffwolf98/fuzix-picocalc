/*
 *	Runs the kernel's own file system code on a disk image in an ordinary
 *	file: thousands of random opens, pipes, removes and so on. Then run.sh
 *	checks the image with fsck.
 *
 *	fs IMAGE SEED STEPS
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
static int image, complaints;

/* Blocks go straight to the image */
static struct blkbuf pool[32];
static int busy[32];

bufptr bread(uint16_t dev, blkno_t blk, bool rewrite)
{
	int i, j = -1;
	for (i = 0; i < 32; i++) {
		if (busy[i] && pool[i].bf_blk == blk) {
			printf("block %d is busy\n", blk);
			exit(1);
		}
		if (!busy[i])
			j = i;
	}
	busy[j] = 1;
	pool[j].bf_dev = dev;
	pool[j].bf_blk = blk;
	if (rewrite)
		memset(pool[j].__bf_data, 0xE5, 512);
	else if (pread(image, pool[j].__bf_data, 512, blk * 512L) != 512) {
		printf("read past the end: block %d\n", blk);
		exit(1);
	}
	return pool + j;
}

int bfree(bufptr b, uint_fast8_t dirty)
{
	if (dirty)
		pwrite(image, b->__bf_data, 512, b->bf_blk * 512L);
	busy[b - pool] = 0;
	return 0;
}
void brelse(bufptr b) { bfree(b, 0); }
void bawrite(bufptr b) { bfree(b, 1); }
bufptr zerobuf(void) { return NULL; }
void bufsync(void) { }

void kputs(const char *s) { printf("kernel: %s", s); complaints++; }
void kprintf(const char *f, ...)
{
	va_list a;
	va_start(a, f);
	printf("kernel: ");
	vprintf(f, a);
	complaints++;
}
void fpanic(char *s) { printf("PANIC %s\n", s); exit(1); }
void validchk(uint16_t dev, const char *p) { }
bool validdev(uint16_t dev) { return true; }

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
int psleep_flags(void *p, unsigned char f) { psleep(p); return 0; }
extern arg_t _open(void), _close(void), _unlink(void), _pipe(void), _mkdir(void),
	_rmdir(void), _rename(void), _link(void), _sync(void), _write(void), _read(void);

static int call(arg_t (*f)(void), uarg_t a, uarg_t b, uarg_t c)
{
	int i, r;
	udata.u_argn = a;
	udata.u_argn1 = b;
	udata.u_argn2 = c;
	udata.u_error = 0;
	r = f();
	for (i = 0; i < 32; i++)
		if (busy[i]) {
			printf("a block stayed busy\n");
			exit(1);
		}
	return r;
}

#define A(x) ((uarg_t)(x))

int main(int argc, char *argv[])
{
	static char a[40], b[40], data[3000], back[3000];
	static struct filesys sb;
	int i, n, steps = atoi(argv[3]), fd[16], nfd = 0, made = 0;
	int32_t p[2];

	image = open(argv[1], 2);
	srand(atoi(argv[2]));
	pread(image, &sb, sizeof(sb), 512);
	for (i = 1; i < NMOUNTS; i++)
		fs_tab[i].m_dev = NO_DEVICE;
	fs_tab[0].m_dev = root_dev;
	fs_tab[0].m_fs = sb;
	udata.u_ptab = &proc;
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
		sprintf(a, "/t%d", rand() % 90);
		sprintf(b, "/t%d", rand() % 90);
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
			a[1] = 'd';
			call(_mkdir, A(a), 0755, 0);
			break;
		case 12:
			a[1] = 'd';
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
	for (n = i = 0; i < ITABSIZE; i++)
		n += i_tab[i].c_refs;
	call(_sync, 0, 0, 0);
	if (n != 2)
		printf("%d references left\n", n);
	printf("%d files opened, %d complaints\n", made, complaints);
	return complaints || n != 2;
}
