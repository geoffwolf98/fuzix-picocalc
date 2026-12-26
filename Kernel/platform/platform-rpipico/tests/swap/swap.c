/* The real swapper.c, with processes that only have their memory: see run.sh */
#include "swapper_c.h"

int printf(const char *, ...); int atoi(const char *); int strcmp(const char *, const char *);
void *malloc(unsigned); void exit(int); int rand(void); void srand(unsigned);
void *memcpy(void *, const void *, unsigned); void *memset(void *, int, unsigned);

struct p_tab ptab[PTABSIZE], *ptab_end = ptab + PTABSIZE, *getproc_nextp = ptab;
uint16_t waitno, swap_dev = 0xFFFF;
uint8_t inswap;
struct sysinfoblk sysinfo;
static uint8_t *want[PTABSIZE], *disk, *chip;
static long outs, ins, nomem, most, biggest;
static int step, bad_reads, fullest;

void kprintf(const char *f, ...) { }
void fpanic(char *s) { printf("panic: %s, step %d\n", s, step); exit(1); }
static void fail(const char *s, int slot) { printf("%s, process %d, step %d\n", s, slot, step); exit(1); }
void swap_blocks(void *a, void *b, size_t n)
{
	uint8_t t[4096]; memcpy(t, a, n); memcpy(a, b, n); memcpy(b, t, n);
}

/* The PSRAM, that now and then gets one wrong */
uint32_t psram_init(uint32_t *b) { return 8192; }
static uint32_t sum(const uint32_t *p) { uint32_t s = 0; int i; for (i = 0; i < 1024; i++) s = (s << 1 | s >> 31) + p[i]; return s; }
uint32_t psram_write(uint32_t a, const uint32_t *p, uint32_t n)
{
	if (n != 4096) fail("bad size", n);
	if (a % 4096 || a + 4096 > POOL_BLOCKS * 4096) fail("bad address", a);
	outs++; memcpy(chip + a, p, 4096); return sum(p);
}
void ramdisk_init(uint32_t base, uint32_t size, uint32_t *b) { if (base != POOL_BLOCKS * 4096 || base + size != 8 << 20) fail("bad place for the RAM disk", 0); }
uint32_t psram_read(uint32_t a, uint32_t *p, uint32_t n)
{
	if (n != 4096) fail("bad size", n);
	ins++; memcpy(p, chip + a, 4096);
	if (rand() % 500 == 0) { p[rand() % 1024] ^= 1 << rand() % 32; bad_reads++; }
	return sum(p);
}
/* or a disk */
static int disk_io(int write)
{
	uint8_t *p = udata.u_dptr, *d = disk + udata.u_block * 512;
	int n = udata.u_nblock * 512;
	if (write) outs++, memcpy(d, p, n); else ins++, memcpy(p, d, n);
	return n;
}
static int d_read(uint_fast8_t m, uint_fast8_t r, uint_fast8_t f) { return disk_io(0); }
static int d_write(uint_fast8_t m, uint_fast8_t r, uint_fast8_t f) { return disk_io(1); }
struct devsw dev_tab[1] = { { 0, 0, d_read, d_write, 0 } };
int d_ioctl(uint16_t d, uint16_t r, char *p) { return 0; }

#define SIZE(p) ((p)->p_top - PROGBASE)
#define STACK 1000	/* where the kernel stack is, in what belongs to a process */

static void check(void)
{
	int i, j, held[PTABSIZE] = {0}, used = 0;
	for (i = 0; i < NUM_ALLOCATION_BLOCKS; i++) {
		struct mapentry *a = allocation_map + i;
		if (a->slot == 0xff) continue;
		if (a->slot >= PTABSIZE) fail("strange slot", a->slot);
		held[a->slot]++;
		for (j = 0; j < i; j++)
			if (allocation_map[j].slot == a->slot && allocation_map[j].block == a->block)
				fail("has a block twice", a->slot);
	}
	for (i = 0; i < PTABSIZE; i++) {
		struct p_tab *p = ptab + i;
		int n = p->p_status == P_EMPTY || !p->p_page ? 0 : get_proc_size_blocks(p);
		if (held[i] != n) fail("holds the wrong amount of memory", i);
		if (p->p_status != P_EMPTY && !p->p_page) used++;
	}
	if (swap_dev == SWAP_PSRAM) {
		static uint8_t there[PTABSIZE][PSRAM_BLOCKS];
		int all = 0;
		memset(there, 0, sizeof(there));
		for (i = 0; i < POOL_BLOCKS; i++) {
			if (pool[i].slot == 0xff) continue;
			if (pool[i].slot >= PTABSIZE || pool[i].block >= PSRAM_BLOCKS) fail("strange swapped block", i);
			if (there[pool[i].slot][pool[i].block]++) fail("swapped twice", pool[i].slot);
			all++;
		}
		for (i = 0; i < PTABSIZE; i++) {
			struct p_tab *p = ptab + i;
			int n = p->p_status != P_EMPTY && !p->p_page ? get_proc_size_blocks(p) : 0;
			for (j = 0; j < PSRAM_BLOCKS; j++)
				if (there[i][j] != (j < n)) fail("the wrong blocks are swapped", i);
		}
		if (all != pool_used || sysinfo.swapusedk != all * 4) fail("swap space lost", all);
		for (i = 0; i < NUM_ALLOCATION_BLOCKS; i++) all += allocation_map[i].slot != 0xff;
		if (all > POOL_BLOCKS) fail("more than fits in the swap space", all);
		if (all > fullest) fullest = all;
	} else if (sysinfo.swapusedk != used * (SWAP_SIZE / 2)) fail("swap space lost", used);
	if (used > most) most = used;
}

static void see(struct p_tab *p)
{
	int s = p - ptab, i, n = SIZE(p);
	if (udata.u_ptab != p) fail("not the one that was asked for", s);
	for (i = STACK; i < n; i++)
		if (progbase[i] != want[s][i]) { printf("at %x of %x: ", i, n); fail("memory changed", s); }
}

static void fill(struct p_tab *p, int from)
{
	int s = p - ptab, i;
	if (SIZE(p) > biggest) biggest = SIZE(p);
	for (i = from; i < SIZE(p); i++) progbase[i] = want[s][i] = rand() >> 8;
}

static struct p_tab *cur;
static void change_to(struct p_tab *p)
{
	contextswitch(p);
	p->p_status = P_RUNNING;
	getproc_nextp = p;
	if (cur && cur != p && cur->p_status == P_RUNNING) {
		cur->p_status = rand() % 3 ? P_SLEEP : P_READY;
		cur->p_waitno = ++waitno;
	}
	cur = p;
	see(p);
}


static struct p_tab *pick(int status)
{
	int i = rand() % PTABSIZE, n;
	for (n = 0; n < PTABSIZE; n++, i = (i + 1) % PTABSIZE)
		if (status ? ptab[i].p_status != P_EMPTY && ptab + i != cur : ptab[i].p_status == P_EMPTY)
			return ptab + i;
	return 0;
}

int main(int argc, char *argv[])
{
	int i, n, steps = atoi(argv[3]), forks = 0;
	int big = atoi(argv[2]) % 2;	/* so that the swap space gets full */
	struct p_tab *p;

	srand(atoi(argv[2]));
	disk = malloc(4 << 20); chip = malloc(8 << 20);
	for (i = 0; i < PTABSIZE; i++) want[i] = malloc(USERMEM);
	pagemap_init();
	if (!strcmp(argv[1], "psram")) {
#ifndef OLD
		psram_swap_init();
#endif
	} else if (!strcmp(argv[1], "disk")) {
		for (i = 0; i < 32; i++) swapmap_init(i);
		swap_dev = 0;
	}
	cur = 0;
	p = ptab; p->p_top = PROGBASE + 8192; p->p_status = P_FORKING;
	pagemap_alloc(p);
	udata.u_ptab = p; udata.u_top = p->p_top; p->p_status = P_RUNNING; cur = p;
	fill(p, STACK);
	for (step = 0; step < steps; step++) {
		check();
		switch (big ? rand() % 8 : rand() % 12) {
		case 0: case 1:		/* fork */
			p = pick(0);
			if (!p) break;
			p->p_top = cur->p_top;
			if (pagemap_alloc(p)) { p->p_page = 0; nomem++; break; }
			p->p_status = P_FORKING;
			memcpy(want[p - ptab], want[cur - ptab], USERMEM);
			clonecurrentprocess(p);
			udata.u_ptab = p;
			cur->p_status = P_READY;
			p->p_status = P_RUNNING; cur = p; forks++;
			see(p);
			fill(p, SIZE(p) / 2);
			break;
		case 2:			/* exit. Its udata is used until the next one is there */
			p = pick(1);
			if (!p) break;
			pagemap_free(cur);
			cur->p_status = P_EMPTY;
			change_to(p);
			break;
		case 3: case 4: case 5:	/* grow or shrink, as exec and brk do */
			n = SIZE(cur);
			i = 4096 + rand() % 61000;
			/* Some get big, as far as the memory goes */
			if (rand() % (big ? 1 : 12) == 0) i = 65536 + rand() % (USERMEM - 65536);
			if (pagemap_realloc(0, i)) { nomem++; if (SIZE(cur) != n) fail("changed size", cur - ptab); }
			if (SIZE(cur) < n) n = SIZE(cur);
			for (i = STACK; i < n; i++) if (progbase[i] != want[cur - ptab][i]) fail("changed by a new size", cur - ptab);
			fill(cur, n);
			break;
		case 6: fill(cur, STACK); break;
		default:
			p = pick(1);
			if (p) change_to(p);
		}
	}
	printf("%d forks, %ld blocks out, %ld in, %d misread, at most %ld swapped out, %ld times no memory, biggest %ld kB, all together at most %d of %d blocks: ok\n",
		forks, outs, ins, bad_reads, most, nomem, biggest / 1024, fullest, POOL_BLOCKS);
	if (big && !strcmp(argv[1], "psram") && fullest < POOL_BLOCKS - 64) { printf("never got full: %d\n", fullest); return 1; }
	return 0;
}
