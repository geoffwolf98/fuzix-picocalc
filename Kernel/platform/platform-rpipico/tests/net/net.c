/* The first processor: the kernel's own socket calls, with a very small rest of
   a kernel around them */
#include <kernel.h>
#include <kdata.h>
#include <tty.h>
#include <netdev.h>
#include "wifi.h"
#include "netcore.h"
#include "devnet.h"
extern int printf(const char *, ...);
extern int rand(void);
extern void srand(unsigned);
extern void exit(int), start_core1(void), usleep(unsigned);
extern int fflush(void *);
extern void bad_link(int);
extern int lost_packets;
struct tv { long s, u; };
extern int gettimeofday(struct tv *, void *);
static long ms(void) { struct tv t; gettimeofday(&t, 0); return t.s % 100000 * 1000 + t.u / 1000; }
extern volatile int network_up;

uint8_t progbase[USERMEM] __attribute__((aligned(8)));
struct oft of_tab[OFTSIZE];
struct cinode i_tab[ITABSIZE];
uint16_t root_dev;
static int bad, checks, beeps, signals;
static uint8_t link_state = WIFI_UP;

int_fast8_t uf_alloc(void) { int i; for (i = 0; i < UFTSIZE; i++) if (udata.u_files[i] == NO_FILE) return i; udata.u_error = EMFILE; return -1; }
int_fast8_t oft_alloc(void) { int i; for (i = 0; i < OFTSIZE; i++) if (!of_tab[i].o_refs) { of_tab[i].o_refs = 1; of_tab[i].o_inode = 0; return i; } udata.u_error = ENFILE; return -1; }
void oft_deref(uint_fast8_t i) { if (!--of_tab[i].o_refs && of_tab[i].o_inode) of_tab[i].o_inode->c_refs--; }
inoptr i_open(uint16_t d, uint16_t n) { int i; for (i = 0; i < ITABSIZE; i++) if (!i_tab[i].c_refs) { memset(&i_tab[i], 0, sizeof(i_tab[i])); i_tab[i].c_refs = 1; return &i_tab[i]; } udata.u_error = ENFILE; return 0; }
void i_deref(inoptr i) { i->c_refs--; }
inoptr getinode(uint_fast8_t fd) { if (fd >= UFTSIZE || udata.u_files[fd] == NO_FILE) { udata.u_error = EBADF; return 0; } return of_tab[udata.u_files[fd]].o_inode; }
uint_fast8_t getmode(inoptr i) { return (i->c_node.i_mode & F_MASK) >> 8; }
usize_t valaddr_r(const uint8_t *p, usize_t n) { return n; }
usize_t valaddr(const uint8_t *p, usize_t n, uint_fast8_t w) { return n; }
usize_t valaddr_w(const uint8_t *p, usize_t n) { return n; }
static struct p_tab me; static void *asleep;
void wakeup(void *p) { if (p == asleep) { asleep = 0; me.p_wait = 0; } }
void ssig(ptptr p, uint_fast8_t s) { signals++; }
bool esuper(void) { return 0; }
uint_fast8_t ptm_can(uint_fast8_t m) { return 0; }
void beep_network(void) { beeps++; }
/* The log of the Wi-Fi has its own test, tests/wifi */
void wifi_log(const struct wifi_status *w, uint32_t now) {}
unsigned long long get_absolute_time(void) { return 0; }
uint32_t to_ms_since_boot(unsigned long long t) { return 0; }
void kputs(const char *p) { printf("%s", p); }
void wifi_get_link(struct wifi_status *s) { memset(s, 0, sizeof(*s)); s->state = link_state; s->address = 0x2B00A8C0; s->netmask = 0xFFFFFF; s->gateway = 0x0100A8C0; }
static int sleeps;
static void (*asleep_now)(void);	/* called once, when it sleeps */
int psleep_flags(void *p, uint_fast8_t f)
{
	if (f & O_NDELAY) { udata.u_error = EAGAIN; return -1; }
	/* Only until somebody calls wakeup() for it */
	me.p_wait = asleep = p;
	do {
		if (sleeps == 3 && asleep_now) asleep_now();
		if (++sleeps > 30000) { printf("asleep for ever\n"); fflush(0); abort(); }
		usleep(100);
		devnet_tick();
	} while (asleep);
	return 0;
}

static void ok(int good, const char *what)
{
	checks++;
	if (!good) { bad++; printf("FAIL  %s (error %d)\n", what, udata.u_error); }
}
static int call(int a, int b, int c, int d, int e, int f, int g)
{
	static arg_t args[7];
	args[0] = a; args[1] = b; args[2] = c; args[3] = d; args[4] = e; args[5] = f; args[6] = g;
	udata.u_argn = (arg_t)args;
	udata.u_argn1 = 12345;	/* as it is: whatever was in the register */
	sleeps = 0;
	return _netcall();
}
static struct sockaddr_in here(int port, uint32_t a)
{
	struct sockaddr_in s;
	memset(&s, 0, sizeof(s));
	s.sin_family = AF_INET; s.sin_port = port << 8 | port >> 8; s.sin_addr.s_addr = a;
	return s;
}
#define LOOP 0x0100007F
static int sock(int t) { return call(0, AF_INET, t, 0, 0, 0, 0); }
static int bind_(int fd, int port) { struct sockaddr_in a = here(port, 0); return call(2, fd, (int)&a, sizeof(a), 0, 0, 0); }
static int conn_(int fd, int port) { struct sockaddr_in a = here(port, LOOP); return call(3, fd, (int)&a, sizeof(a), 0, 0, 0); }
static int listen_(int fd) { return call(1, fd, 5, 0, 0, 0, 0); }
static int acc(int fd, struct sockaddr_in *a) { int n = sizeof(*a); return call(4, fd, (int)a, a ? (int)&n : 0, 0, 0, 0); }
static void slow(int fd, int wait) { of_tab[udata.u_files[fd]].o_access = O_RDWR | (wait ? 0 : O_NDELAY); }
static int rw(int fd, void *p, int n, int w)
{
	inoptr i = getinode(fd);
	udata.u_base = p; udata.u_count = n; udata.u_done = 0; udata.u_error = 0; sleeps = 0;
	n = w ? sock_write(i, of_tab[udata.u_files[fd]].o_access) : sock_read(i, of_tab[udata.u_files[fd]].o_access);
	return udata.u_error ? -1 : n;
}
static void shut(int fd)
{
	sock_close(getinode(fd));
	oft_deref(udata.u_files[fd]);
	udata.u_files[fd] = NO_FILE;
}
static void settle(void) { int i; for (i = 0; i < 30; i++) { usleep(300); devnet_tick(); } }

struct tty ttydata[NUM_DEV_TTY + 1];
static uint8_t keys[8];
struct s_queue ttyinq[NUM_DEV_TTY + 1] = { [0 ... NUM_DEV_TTY] = { keys, keys, keys, 8, 0, 4 } };
/* What can be read (and 100 times what can be written) */
static int ready(int in, int out, int wait)
{
	struct wait_for w = { in, out, wait };
	sleeps = 0;
	return devnet_wait((char *)&w) < 0 ? -1 : w.in + 1000 * w.out;
}

static uint8_t big[2][60000], got[2][60000];

/* From one socket to another, while the program sleeps */
static int wake_fd, to_port;
static void wake_up_call(void)
{
	int e = udata.u_error, n = sleeps;
	struct sockaddr_in a = here(to_port, LOOP);
	asleep_now = 0;
	call(6, wake_fd, (int)"wake", 4, 0, (int)&a, sizeof(a));
	sleeps = n; udata.u_error = e;
}

/* Both ways at once, in random pieces, and compared */
static int pump(int a, int b, int total)
{
	int fd[2] = { a, b }, out[2] = { 0, 0 }, in[2] = { 0, 0 }, i, n, idle = 0;
	for (i = 0; i < total; i++) { big[0][i] = rand(); big[1][i] = rand(); }
	slow(a, 0); slow(b, 0);
	while (in[0] < total || in[1] < total) {
		int moved = 0;
		i = rand() & 1;
		n = 1 + rand() % 4000;
		if (n > total - out[i]) n = total - out[i];
		if (n && (n = rw(fd[i], big[i] + out[i], n, 1)) > 0) { out[i] += n; moved = 1; }
		else if (n < 0 && udata.u_error != EAGAIN) return 1;
		n = 1 + rand() % 3000;
		if (n > total - in[i]) n = total - in[i];
		if (n && (n = rw(fd[i], got[i] + in[i], n, 0)) > 0) { in[i] += n; moved = 1; }
		else if (n < 0 && udata.u_error != EAGAIN) return 2;
		if (moved) idle = 0;
		else { usleep(50); devnet_tick(); if (++idle > 100000) return 3; }
	}
	slow(a, 1); slow(b, 1);
	return memcmp(big[0], got[1], total) || memcmp(big[1], got[0], total) ? 4 : 0;
}

int main(int argc, char **argv)
{
	struct sockaddr_in a, b;
	struct ifreq ifr;
	struct net_line l;
	uint8_t buf[2000];
	int s, c, v, i, n, fds[20], steps = atoi(argv[1]);

	udata.u_ptab = &me;
	srand(argc > 2 ? atoi(argv[2]) : 1);
	memset(udata.u_files, NO_FILE, UFTSIZE);
	netdev_init();
	start_core1();
	usleep(20000);
	network_up = 0;
	ok(sock(SOCK_STREAM) == -1 && udata.u_error == ENETDOWN, "no network");
	network_up = 1;
	devnet_tick(); devnet_tick();
	ok(beeps == 1, "one beep");

	/* TCP */
	s = sock(SOCK_STREAM);
	ok(s >= 0 && bind_(s, 21) == 0 && listen_(s) == 0, "listen");
	slow(s, 0); ok(acc(s, &a) == -1 && udata.u_error == EAGAIN, "accept without waiting"); slow(s, 1);
	ok(ready(1 << s, 0, 0) == 0 && ready(1 << s, 0, 50) == 0, "nobody there yet");
	c = sock(SOCK_STREAM);
	ok(c >= 0 && c != s && conn_(c, 21) == 0, "connect");
	ok(ready(1 << s, 0, -1) == 1 << s, "somebody is there");
	v = acc(s, &a);
	ok(v >= 0 && a.sin_addr.s_addr == LOOP, "accept");
	n = sizeof(b); ok(call(5, c, (int)&b, (int)&n, 0, 0, 0) == 0 && b.sin_port == a.sin_port, "getsockname");
	n = sizeof(b); ok(call(9, c, (int)&b, (int)&n, 0, 0, 0) == 0 && b.sin_port == (21 << 8), "getpeername");
	ok(ready(1 << v | 1 << c, 1 << c, 0) == 1000 << c, "can write");
	ok(rw(c, "x", 1, 1) == 1 && ready(1 << v | 1 << c, 0, -1) == 1 << v && rw(v, buf, 9, 0) == 1 && ready(1 << v, 0, 0) == 0, "can read");
	slow(c, 0); while (rw(c, big[0], 3000, 1) > 0); settle();
	while (rw(c, big[0], 3000, 1) > 0) settle();
	ok(ready(0, 1 << c, 20) == 0, "full"); slow(v, 0);
	for (i = 0; i < 200 && (rw(v, got[0], 9000, 0) > 0 || i < 100); i++) settle();
	ok(ready(1 << v, 1 << c, 0) == 1000 << c, "and empty again"); slow(c, 1); slow(v, 1);
	{	/* a terminal, a whole line at a time and then each key */
		static struct cinode tty; int f = uf_alloc(); udata.u_files[f] = oft_alloc();
		of_tab[udata.u_files[f]].o_inode = &tty; tty.c_refs = 1; tty.c_node.i_mode = F_CDEV; tty.c_node.i_addr[0] = 0x0201;
		ttydata[1].termios.c_lflag = ICANON; keys[7] = 'a'; keys[0] = '\r'; ttyinq[1].q_head = keys + 7; ttyinq[1].q_count = 2;
		ok(ready(1 << f, 0, 0) == 0, "half a line"); keys[0] = '\n'; ok(ready(1 << f, 0, 0) == 1 << f, "a line, round the end");
		ttydata[1].termios.c_lflag = 0; keys[0] = 0; ok(ready(1 << f, 0, 0) == 1 << f, "a key");
		ttyinq[1].q_count = 0; ok(ready(1 << f | 1 << v, 0, 30) == 0, "no key");
		tty.c_node.i_mode = F_PIPE; tty.c_writers = tty.c_readers = 1; ok(ready(1 << f, 1 << f, 0) == 1000 << f, "empty pipe");
		tty.c_writers = 0; ok(ready(1 << f, 0, 0) == 1 << f, "end of a pipe"); tty.c_refs = 2; oft_deref(udata.u_files[f]); udata.u_files[f] = NO_FILE;
		ok(ready(1 << f, 0, 0) == -1 && udata.u_error == EBADF, "no such file"); udata.u_error = 0; }
	ok(rw(c, "hello", 5, 1) == 5 && rw(v, buf, 100, 0) == 5 && !memcmp(buf, "hello", 5), "one way");
	ok(rw(v, "you", 3, 1) == 3 && rw(c, buf, 2, 0) == 2 && rw(c, buf + 2, 9, 0) == 1 && !memcmp(buf, "you", 3), "and back, in pieces");
	i = pump(c, v, 60000); ok(!i, "60 kB both ways"); if (i) printf("pump %d\n", i);
	{	/* nothing gets through: a byte at a time, and "ready" has to agree with write() */
		int keys = 0, tries = 0, wrong = 0; long start = ms();
		slow(c, 0); slow(v, 0); little_memory(1); bad_link(1);
		while (ms() - start < 1500) {
			if (ready(0, 1 << c, 0) != 1000 << c) { usleep(500); devnet_tick(); continue; }
			tries++;
			if (rw(c, "k", 1, 1) == 1) keys++; else wrong++;
		}
		bad_link(0); little_memory(0);
		for (start = ms(), i = 0; i < keys && ms() - start < 10000; ) { if ((n = rw(v, got[0], 999, 0)) > 0) i += n; usleep(500); devnet_tick(); }
		slow(c, 1); slow(v, 1); lost_packets = 0;
		printf("no link: %d bytes taken, %d of %d tries for nothing\n", keys, wrong, tries);
		ok(i == keys && keys >= 10 && wrong < 20, "ready to write"); }
	{	/* typing over a bad link: 60 keys, 30 ms apart, and each comes back */
		long sent[60], worst = 0, sum = 0; int k = 0, back = 0, held = 0, refused = 0; char echo[60]; long start = ms();
		slow(c, 0); slow(v, 0); bad_link(10);
		while (back < 60 && ms() - start < 30000) {
			if (k < 60 && ms() - start >= k * 30 && rw(c, "k", 1, 1) == 1) sent[k++] = ms();
			if (!held && (n = rw(v, echo, 60, 0)) > 0) held = n;
			if (held && (n = rw(v, echo, held, 1)) > 0) { held -= n; memmove(echo, echo + n, held); }
			else if (held) refused++;
			for (n = rw(c, buf, 60, 0); n > 0; n--) { long d = ms() - sent[back++]; sum += d; if (d > worst) worst = d; }
			usleep(500); devnet_tick();
		}
		bad_link(0); slow(c, 1); slow(v, 1);
		printf("keys over a bad link: %d packets lost, %d back, on average %ld ms, at worst %ld ms, %d times full\n", lost_packets, back, sum / 60, worst, refused);
		ok(back == 60 && lost_packets, "keys over a bad link"); }
	slow(c, 0); ok(rw(c, buf, 9, 0) == -1 && udata.u_error == EAGAIN, "read without waiting"); slow(c, 1);
	/* half closed */
	ok(rw(c, "last", 4, 1) == 4 && call(8, c, 1, 0, 0, 0, 0) == 0, "shutdown");
	ok(rw(v, buf, 9, 0) == 4 && rw(v, buf, 9, 0) == 0 && rw(v, buf, 9, 0) == 0, "then the end");
	ok(rw(v, "more", 4, 1) == 4 && rw(c, buf, 9, 0) == 4, "the other way still works");
	signals = 0; ok(rw(c, "x", 1, 1) == -1 && udata.u_error == EPIPE && signals == 1, "SIGPIPE");
	shut(v); ok(rw(c, buf, 9, 0) == 0, "closed"); shut(c);
	/* data, then closed at once */
	c = sock(SOCK_STREAM); ok(conn_(c, 21) == 0, "again"); rw(c, big[0], 3000, 1); shut(c);
	v = acc(s, 0); for (n = 0; (i = rw(v, got[0] + n, 700, 0)) > 0; n += i);
	ok(n == 3000 && i == 0 && !memcmp(got[0], big[0], n), "all of it arrives after close"); shut(v);
	/* reset, after some data */
	c = sock(SOCK_STREAM); conn_(c, 21); v = acc(s, 0);
	rw(v, "unread", 6, 1); rw(c, "kept", 4, 1); settle(); shut(c); settle();
	ok(rw(v, buf, 9, 0) == 4, "data before a reset"); i = rw(v, buf, 9, 0);
	ok(i == -1 && udata.u_error == ECONNRESET, "reset"); ok(rw(v, buf, 9, 0) == 0, "then the end"); shut(v);
	c = sock(SOCK_STREAM); ok(conn_(c, 4444) == -1 && udata.u_error == ECONNREFUSED, "refused"); shut(c);
	c = sock(SOCK_STREAM); ok(bind_(c, 21) == -1 && udata.u_error == EADDRINUSE, "in use"); shut(c);
	/* a queue, and in turn */
	for (i = 0; i < 4; i++) { fds[i] = sock(SOCK_STREAM); ok(conn_(fds[i], 21) == 0, "queue"); buf[0] = 'a' + i; rw(fds[i], buf, 1, 1); }
	for (i = 0; i < 3; i++) { v = acc(s, 0); ok(v >= 0 && rw(v, buf, 9, 0) == 1 && buf[0] == 'a' + i, "in turn"); fds[4 + i] = v; }
	{
		int more[NSOCKET - 8];
		for (i = 0; i < NSOCKET - 8; i++) ok((more[i] = sock(SOCK_DGRAM)) >= 0, "a socket for each");
		c = sock(SOCK_STREAM); ok(c == -1 && udata.u_error == ENOBUFS, "no more sockets");
		for (i = 0; i < NSOCKET - 8; i++) shut(more[i]);
	}
	for (i = 0; i < 7; i++) shut(fds[i]);
	shut(s); settle();
	/* each of them wakes the one who waits for it, also the last */
	{
		int all[NSOCKET], k, slept = 0;
		for (i = 0; i < NSOCKET; i++) { all[i] = sock(SOCK_DGRAM); ok(all[i] >= 0 && bind_(all[i], 6000 + i) == 0, "all sockets"); }
		for (k = 0; k < 20; k++)
			for (i = 0; i < NSOCKET; i++) {
				wake_fd = all[!i]; to_port = 6000 + i; asleep_now = wake_up_call;
				ok(ready(1 << all[i], 0, -1) == 1 << all[i], "each wakes"); slept += sleeps;
				ok(rw(all[i], buf, 9, 0) == 4, "and has it");
			}
		ok(slept > 0, "it did wait");
		for (i = 0; i < NSOCKET; i++) shut(all[i]);
		settle();
	}
	s = sock(SOCK_STREAM); ok(bind_(s, 21) == 0 && listen_(s) == 0, "the port again at once"); shut(s);

	/* UDP */
	s = sock(SOCK_DGRAM); c = sock(SOCK_DGRAM);
	ok(bind_(s, 53) == 0 && conn_(c, 53) == 0, "UDP");
	ok(sleeps == 0, "UDP connects without a wait: nothing would wake it");
	ok(rw(c, "one", 3, 1) == 3 && rw(c, "three", 5, 1) == 5, "UDP send"); settle();
	n = sizeof(a); i = call(7, s, (int)buf, 100, 0, (int)&a, (int)&n);
	ok(i == 3 && a.sin_addr.s_addr == LOOP && n == sizeof(a), "recvfrom");
	n = sizeof(b); ok(call(7, s, (int)buf, 2, 0, (int)&b, (int)&n) == 2, "cut short");
	ok(call(6, s, (int)"answer", 6, 0, (int)&a, sizeof(a)) == 6 && rw(c, buf, 99, 0) == 6, "sendto");
	slow(c, 0); ok(rw(c, buf, 99, 0) == -1 && udata.u_error == EAGAIN, "nothing left"); slow(c, 1);
	ok(rw(c, big[0], 1473, 1) == -1 && udata.u_error == EMSGSIZE, "too big");
	for (i = 0; i < 20; i++) rw(c, "flood", 5, 1); settle();
	for (i = 0; i < 4; i++) ok(rw(s, buf, 99, 0) == 5, "flood");
	shut(s); shut(c);

	/* ping */
	c = sock(SOCK_RAW); ok(c >= 0 && conn_(c, 0) == 0, "raw");
	memset(buf, 0, 16); buf[0] = 8; buf[4] = 0x12; { uint32_t sum = 0; for (i = 0; i < 16; i += 2) sum += buf[i] << 8 | buf[i + 1]; sum = ~sum; buf[2] = sum >> 8; buf[3] = sum; }
	ok(rw(c, buf, 16, 1) == 16, "ping"); i = rw(c, buf, 99, 0);
	ok(i == 36 && buf[0] == 0x45 && buf[20] == 0 && buf[24] == 0x12, "its answer");
	ok(sock_ioctl(getinode(c), SIOCSTTL, (char *)3) == 0, "ttl");
	memcpy(ifr.ifr_name, "wlan0", 6);
	ok(sock_ioctl(getinode(c), SIOCGIFBRDADDR, (char *)&ifr) == 0 && ifr.ifr_addr.sa.sin.sin_addr.s_addr == 0xFF00A8C0, "ifconfig");
	l.index = 0; ok(devnet_line((char *)&l) == 0 && l.kind == NET_RAW, "netstat"); ok(devnet_line((char *)&l) == -1, "end of netstat");
	shut(c);

	/* Anything at all, for memory faults and things that are never given back */
	for (i = 0; i < 12; i++) fds[i] = -1;
	for (n = 0; n < steps; n++) {
		i = rand() % 12;
		udata.u_error = 0;
		if (fds[i] < 0) { if ((fds[i] = sock(1 + rand() % 3)) >= 0) slow(fds[i], 0); continue; }
		switch (rand() % 9) {
		case 0: bind_(fds[i], 2000 + rand() % 3); break;
		case 1: listen_(fds[i]); break;
		case 2: conn_(fds[i], 2000 + rand() % 3); break;
		case 3: { int j = rand() % 12; if (fds[j] < 0 && (fds[j] = acc(fds[i], 0)) >= 0) slow(fds[j], 0); } break;
		case 4: case 5: rw(fds[i], big[0], rand() % 1500, 1); break;
		case 6: rw(fds[i], buf, rand() % 1500, 0); break;
		case 7: call(8, fds[i], rand() % 3, 0, 0, 0, 0); break;
		case 8: shut(fds[i]); fds[i] = -1; break;
		}
		if (rand() % 4 == 0) { usleep(rand() % 200); devnet_tick(); }
	}
	for (i = 0; i < 12; i++) if (fds[i] >= 0) shut(fds[i]);
	settle();
	for (i = 0; i < NSOCKET; i++) ok(sockets[i].s_state == SS_UNUSED, "sockets given back");
	for (i = 0; i < OFTSIZE; i++) ok(!of_tab[i].o_refs, "files given back");
	/* and it still works */
	s = sock(SOCK_STREAM); ok(bind_(s, 80) == 0 && listen_(s) == 0, "after all that");
	c = sock(SOCK_STREAM); ok(conn_(c, 80) == 0 && (v = acc(s, 0)) >= 0 && !pump(c, v, 60000), "60 kB after all that");
	printf("%d checks, %d bad\n", checks, bad);
	fflush(0);
	exit(bad != 0);
}
