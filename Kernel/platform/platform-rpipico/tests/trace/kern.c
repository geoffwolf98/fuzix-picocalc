/* The real trace.c, and processes that do what script() says. See run.sh */
#include "trace.c"

int printf(const char *, ...); void exit(int); char *getenv(const char *);

struct p_tab ptab[PTABSIZE], *ptab_end = ptab + PTABSIZE;
oft of_tab[OFTSIZE];
cinode i_tab[ITABSIZE];
uint8_t progbase[USERMEM] __attribute__((aligned(4096)));
uint16_t maxproc = PTABSIZE;
static uint32_t now = 1000;
static int step, reading, asleep;

unsigned long long time_us_64(void) { return now += 100; }
bool esuper(void) { return 0; }
void wakeup(void *p) { if (p == ring) asleep = 0; }
/* Addresses under 64k are no memory */
usize_t valaddr_r(const uint8_t *p, usize_t n) { return (uint32_t)p < 65536 ? 0 : n; }
int uget(const void *f, void *t, size_t n) { memcpy(t, f, n); return 0; }
int uput(const void *f, void *t, size_t n) { memcpy(t, f, n); return 0; }

/* The udata of each: only the current directory and the files */
static struct { int cwd; uint8_t files[UFTSIZE]; } open[PTABSIZE];
int peek_udata(ptptr p, uint32_t at, uint32_t *to, uint32_t bytes)
{
	int i = p - ptab;
	if (at == offsetof(struct u_data, u_cwd)) *to = (uint32_t)(i_tab + open[i].cwd);
	else memcpy(to, (uint8_t *)open[i].files + (int)(at - offsetof(struct u_data, u_files)), bytes);
	return 0;
}

static int timers;
void ptimer_insert(void) { timers++; }

static void me(int slot) { udata.u_ptab = ptab + slot; }

static void in(int slot, int call, uint32_t a, uint32_t b, uint32_t c)
{
	me(slot);
	udata.u_callno = call; udata.u_argn = a; udata.u_argn1 = b; udata.u_argn2 = c;
	trace_enter();
}
static void out(int slot, int call, uint32_t a, uint32_t b, uint32_t c, uint32_t r, int e)
{
	me(slot);
	udata.u_callno = call; udata.u_argn = a; udata.u_argn1 = b; udata.u_argn2 = c;
	udata.u_retval = r; udata.u_error = e;
	trace_leave();
}
static void both(int call, uint32_t a, uint32_t b, uint32_t c, uint32_t r, int e)
{
	in(4, call, a, b, c); out(4, call, a, b, c, r, e);
}

static int fds[2] = { 5, 6 }, status = 3 << 8;
static long place = 12;

/* What process 20 does, and its child 21. Each time that strace waits */
static int script(void)
{
	int i;
	switch (step++) {
	case 0: both(1, (int)"/etc/passwd", 0, 0, 3, 0); both(1, (int)"/none", 0x501, 0644, -1, 2); break;
	case 1: both(7, 3, (int)"root:x:0:0\nand a lot more of this", 512, 33, 0); break;
	case 2: both(8, 1, (int)"a\t\"b\"\\\001\n", 8, 8, 0); both(7, 3, 5, 10, -1, 14); break;
	case 3: in(4, 9, 3, (int)&place, 1); place = 512; out(4, 9, 3, (int)&place, 1, 0, 0); break;
	case 4: both(5, (int)"/one", (int)"/two", 0, 0, 0); both(40, (int)fds, 0, 0, 0, 0); break;
	case 5: both(35, 14, 0x20001234, 0, 0, 0); me(4); trace_signal(14); both(31, 4096, 0, 0, 0x20012000, 0); break;
	case 6: in(4, 32, 0, 0, 0); ptab[5].p_pid = 21; ptab[5].p_status = P_READY; ptab[5].p_pptr = ptab + 4;
		out(5, 32, 0, 0, 0, 0, 0); break;
	case 7: in(5, 23, (int)"/bin/ls", 0x20011000, 0x20011100); in(5, 7, 0, 0, 4); break;
	case 8: out(4, 32, 0, 0, 0, 21, 0); in(4, 55, -1, (int)&status, 0); break;
	case 9: out(5, 7, 0, (int)"abcd", 4, 4, 0); in(5, 0, 3, 0, 0); ptab[5].p_status = P_ZOMBIE; break;
	case 10: ptab[5].p_status = P_EMPTY; out(4, 55, -1, (int)&status, 0, 21, 0); break;
	case 11: both(6, (int)"/a/very/long/name/that/does/not/fit", 0, 0, 0, 0); break;
	/* More than there is room for */
	case 12: for (i = 0; i < 200; i++) both(18, 0, 0, 0, 20, 0); break;
	default: in(4, 0, 0, 0, 0); ptab[4].p_status = P_ZOMBIE;
	}
	return 0;
}

static struct trace_record *to;
static int got;

void psleep(void *event)
{
	ptptr p = udata.u_ptab;
	if (event == &used && !getenv("SLOW")) {	/* a program waits for strace */
		extern void deliver(void);
		deliver();
		me(4);
	} else
		now += 100000;
	me(p - ptab);
}

int psleep_flags(void *event, uint_fast8_t f)
{
	if (!timers) { printf("it would sleep for ever\n"); exit(1); }
	timers = 0;
	int e = udata.u_error;	/* each process has its own */
	script();
	me(3);
	udata.u_error = e;
	return 0;
}

/* The program was held up: strace reads what there is and shows it */
extern void show_these(void *r, int n);
void deliver(void)
{
	static struct trace_record r[TRACE_MOST];
	int n;
	me(3);
	n = trace_read((char *)r);
	show_these(r, n);
}

int kernel_ioctl(int request, void *data)
{
	int r;
	me(3);
	udata.u_error = 0;
	r = trace_ioctl(request, data);
	return udata.u_error ? -udata.u_error : r;
}

static void process(int slot, int pid, const char *name, int cwd)
{
	ptab[slot].p_pid = pid; ptab[slot].p_status = P_SLEEP; ptab[slot].p_pptr = ptab;
	memcpy(ptab[slot].p_name, name, 8);
	open[slot].cwd = cwd;
	memset(open[slot].files, 255, UFTSIZE);
}
static void inode(int i, int num, int mode, int size, int rdev)
{
	i_tab[i].c_num = num; i_tab[i].c_node.i_mode = mode; i_tab[i].c_node.i_size = size; i_tab[i].c_node.i_addr[0] = rdev;
}
void setup(void)
{
	memset(ptab, 0, sizeof(ptab));
	inode(0, 1, 040755, 512, 0); inode(1, 30, 020600, 0, 513); inode(2, 31, 0100644, 72, 0);
	inode(3, 77, 010000, 5, 0); inode(4, 99, 0100600, 1000, 0); inode(5, 40, 040755, 64, 0);
	of_tab[0].o_inode = i_tab + 1; of_tab[0].o_access = 2; of_tab[0].o_refs = 3;
	of_tab[1].o_inode = i_tab + 2; of_tab[2].o_inode = i_tab + 3; of_tab[2].o_access = 1; of_tab[3].o_inode = i_tab + 4;
	process(0, 1, "init\0\0\0", 0); process(3, 10, "strace\0", 0); process(4, 20, "longname", 5);
	open[4].files[0] = open[4].files[2] = 0; open[4].files[3] = 1; open[4].files[4] = 2; open[4].files[15] = 3;
	open[3].files[0] = 0;
	udata.u_ptab = ptab + 3;
}
