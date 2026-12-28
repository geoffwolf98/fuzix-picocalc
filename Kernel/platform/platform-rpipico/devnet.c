/* Sockets for programs, the half in the kernel. See netcore.h */
#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <tty.h>
#include "devpty.h"
#include <netdev.h>
#include "wifi.h"
#include "netcore.h"
#include "devnet.h"
#include "beep.h"
#include "wifilog.h"
#ifndef NET_TEST
#include "picosdk.h"
#endif

#if NSOCKET != NET_SOCKETS
#error "NET_SOCKETS is wrong"
#endif
#if NSOCKET > 16
#error "a bit for each socket: see struct waiter"
#endif

#define swap16(x) ((uint16_t)((x) << 8 | (x) >> 8))
#define R net_request

uint8_t sock_wake[NSOCKET];
static uint8_t seen[NSOCKET];

static int ask(uint_fast8_t op, struct socket *s)
{
	R.sock = s->s_num;
	__dmb();
	R.op = op;
	while (R.op != NET_IDLE)
		tight_loop_contents();
	__dmb();
	return R.result;
}

static uint8_t to_errno(int r)
{
	static const uint8_t e[] = {
		0, EAGAIN, ENOBUFS, EADDRINUSE, ECONNREFUSED, ECONNRESET, ETIMEDOUT,
		EHOSTUNREACH, ENOTCONN, ENETDOWN, EINVAL, EMSGSIZE
	};
	return e[-r];
}

/* Sets the error of the system call. 1: wait and try again */
static int outcome(int r)
{
	if (r == NET_AGAIN)
		return 1;
	if (r < 0)
		udata.u_error = to_errno(r);
	return 0;
}

static void poke(uint_fast8_t n)
{
	sock_wake[n] = 1;
	wakeup(sock_wake + n);
}

/* With interrupts off. Takes over what the second core says. */
static void update(struct socket *s)
{
	struct net_state *t = &net_state[s->s_num];
	uint_fast8_t flags;

	seen[s->s_num] = t->changes;
	__dmb();
	flags = t->flags;
	if (flags & NET_EOF)
		s->s_iflags |= SI_EOF;
	if (flags & NET_DEAD) {
		/* After that a read tells it, see tcp_take() */
		if (s->s_state == SS_CONNECTING)
			s->s_error = to_errno(t->error);
		if (s->s_state >= SS_CONNECTING)
			s->s_state = SS_CLOSED;
	} else if ((flags & NET_CONNECTED) && s->s_state == SS_CONNECTING)
		s->s_state = SS_CONNECTED;
}

/*
 * Those that sleep in devnet_wait(), and for what. The timer looks for them, as each
 * time one of them runs its memory has to be moved, or even comes from the swap.
 */
#define WAITERS 8
#define WAIT_FILES 6
static struct waiter {
	ptptr who;		/* NULL: not in use */
	inoptr file[WAIT_FILES];	/* all that are no sockets */
	uint8_t in, out;	/* a bit for each of those */
	uint8_t files;
	uint16_t socks;		/* a bit for each socket */
	uint8_t send;		/* for room to send, too */
	uint8_t ends;		/* there is a time */
	uint32_t until;
} waiter[WAITERS];
static uint8_t others;		/* for whom there was no place: 20 times a second */
static uint32_t wait_ticks;

/* Not for sockets. The timer uses it too */
static uint_fast8_t file_can(inoptr ino)
{
	switch (getmode(ino)) {
	case MODE_R(F_PIPE):
		return (ino->c_node.i_size || !ino->c_writers ? NET_CAN_READ : 0) |
			(ino->c_node.i_size < 4096 || !ino->c_readers ? NET_CAN_WRITE : 0);
	case MODE_R(F_CDEV):
		if (major(ino->c_node.i_addr[0]) == 2 && !tty_can_read(minor(ino->c_node.i_addr[0])))
			return NET_CAN_WRITE;
		if (major(ino->c_node.i_addr[0]) == PTY_MAJOR)
			return ptm_can(minor(ino->c_node.i_addr[0]));
	}
	return NET_CAN_READ | NET_CAN_WRITE;
}

/* Fills in what would not have to wait. Returns how many, or -1. x is told what to
   look for, if it is there, and has more files than it can hold if it cannot */
static int now_ready(struct wait_for *w, struct waiter *x)
{
	uint16_t in = w->in, out = w->out;
	uint_fast8_t fd, can, i, o, s;
	int n = 0;
	inoptr ino;

	w->in = w->out = 0;
	if (x)
		x->in = x->out = x->files = x->socks = x->send = 0;
	for (fd = 0; fd < UFTSIZE; fd++) {
		i = in >> fd & 1;
		o = out >> fd & 1;
		if (!(i | o))
			continue;
		ino = getinode(fd);
		if (ino == NULLINODE)
			return -1;
		if (getmode(ino) == MODE_R(F_SOCK)) {
			s = ino->c_node.i_addr[0];
			can = ask(NET_READY, &sockets[s]);
			if (x) {
				x->socks |= 1 << s;
				x->send |= o;
			}
		} else {
			can = file_can(ino);
			if (x && x->files < WAIT_FILES) {
				x->file[x->files] = ino;
				x->in |= i << x->files;
				x->out |= o << x->files++;
			} else if (x)
				x->files = WAIT_FILES + 1;
		}
		if (i && (can & NET_CAN_READ))
			w->in |= 1 << fd, n++;
		if (o && (can & NET_CAN_WRITE))
			w->out |= 1 << fd, n++;
	}
	return n;
}

/* With interrupts off. One whose program was killed there is free again */
static struct waiter *new_waiter(void)
{
	struct waiter *x;

	for (x = waiter; x < waiter + WAITERS; x++)
		if (!x->who || x->who == udata.u_ptab || x->who->p_wait != x)
			return x;
	return NULL;
}

int devnet_wait(char *data)
{
	struct wait_for w, r;
	struct waiter *x;
	uint32_t start = wait_ticks, ticks = 0;
	irqflags_t irq;
	int n;

	if (uget(data, &w, sizeof(w)))
		return -1;
	if (w.wait >= 0)
		ticks = (uint32_t)w.wait / 1000 * TICKSPERSEC + (uint32_t)w.wait % 1000 * TICKSPERSEC / 1000;
	for (;;) {
		r = w;
		irq = di();
		x = new_waiter();
		n = now_ready(&r, x);
		if (n || (w.wait >= 0 && wait_ticks - start >= ticks))
			break;
		if (x && x->files <= WAIT_FILES) {
			x->ends = w.wait >= 0;
			x->until = start + ticks;
			x->who = udata.u_ptab;
			n = psleep_flags(x, 0);
			/* Once awake its place may have gone to another already */
			if (x->who == udata.u_ptab)
				x->who = NULL;
		} else {
			others = 1;
			n = psleep_flags(&others, 0);
		}
		if (n)
			break;		/* a signal */
		irqrestore(irq);
	}
	irqrestore(irq);
	if (n < 0 || uput(&r, data, sizeof(r)))
		return -1;
	return n;
}

static bool to_wake(struct waiter *x, uint_fast16_t changed)
{
	uint_fast8_t i, can;

	/* Room to send can come from any socket, or from memory that is free again */
	if ((x->socks & changed) || (x->send && (changed || wait_ticks % (TICKSPERSEC / 20) == 0)))
		return true;
	if (x->ends && (int32_t)(wait_ticks - x->until) >= 0)
		return true;
	for (i = 0; i < x->files; i++) {
		can = file_can(x->file[i]);
		if (((x->in >> i & 1) && (can & NET_CAN_READ)) || ((x->out >> i & 1) && (can & NET_CAN_WRITE)))
			return true;
	}
#ifndef NET_TEST
	/* To be safe, should a change ever be missed */
	if (wait_ticks % (TICKSPERSEC * 5) == 0)
		return true;
#endif
	return false;
}

/* changed: a bit for each socket where something happened */
static void wake_waiters(uint_fast16_t changed)
{
	struct waiter *x;

	wait_ticks++;
	for (x = waiter; x < waiter + WAITERS; x++)
		if (x->who && x->who->p_wait == x && to_wake(x, changed))
			wakeup(x);
	if (others && (changed || wait_ticks % (TICKSPERSEC / 20) == 0)) {
		others = 0;
		wakeup(&others);
	}
}

void devnet_tick(void)
{
	uint_fast16_t changed = 0;
	static uint32_t old_state;
	struct wifi_status w;
	struct socket *s;

	for (s = sockets; s < sockets + NSOCKET; s++)
		if (s->s_state != SS_UNUSED && seen[s->s_num] != net_state[s->s_num].changes) {
			update(s);
			poke(s->s_num);
			changed |= 1 << s->s_num;
		}
	wake_waiters(changed);
	wifi_get_link(&w);
	if (w.state != old_state) {
		if (w.state == WIFI_UP)
			beep_network();
		wifi_log(&w, to_ms_since_boot(get_absolute_time()) / 1000);
		old_state = w.state;
	}
}

static struct socket *new_socket(void)
{
	struct socket *s;

	for (s = sockets; s < sockets + NSOCKET; s++)
		if (s->s_state == SS_UNUSED) {
			s->s_num = s - sockets;
			return s;
		}
	return NULL;
}

void netproto_setup(struct socket *s)
{
	sock_wake[s->s_num] = 0;
	memset(&s->src_addr, 0, sizeof(s->src_addr));
	memset(&s->dst_addr, 0, sizeof(s->dst_addr));
	s->src_addr.sa.family = s->dst_addr.sa.family = AF_INET;
	s->src_len = s->dst_len = sizeof(struct sockaddr_in);
}

int netproto_socket(void)
{
	static const uint8_t protocol[] = { IPPROTO_TCP, IPPROTO_UDP, IPPROTO_ICMP };
	arg_t *a = udata.u_net.args;
	struct socket *s;
	uint_fast8_t kind;
	int r;

	if (a[1] != AF_INET) {
		udata.u_error = EAFNOSUPPORT;
		return 0;
	}
	if (a[2] == SOCK_STREAM)
		kind = NET_TCP;
	else if (a[2] == SOCK_DGRAM)
		kind = NET_UDP;
	else if (a[2] == SOCK_RAW)
		kind = NET_RAW;
	else {
		udata.u_error = EPROTONOSUPPORT;
		return 0;
	}
	if (a[3] && a[3] != protocol[kind]) {
		udata.u_error = EPROTONOSUPPORT;
		return 0;
	}
	s = new_socket();
	if (!s) {
		udata.u_error = ENOBUFS;
		return 0;
	}
	R.arg = kind;
	r = ask(NET_OPEN, s);
	if (r < 0)
		return outcome(r);
	net_setup(s);
	s->s_type = kind;
	s->s_class = a[2];
	s->s_protocol = protocol[kind];
	seen[s->s_num] = net_state[s->s_num].changes;
	s->s_state = SS_UNCONNECTED;
	udata.u_net.sock = s->s_num;
	return 0;
}

/* Only against sockets of the same kind, and not the visitors of a server */
int netproto_find_local(struct ksockaddr *a)
{
	struct socket *me = sockets + udata.u_net.sock;
	struct socket *s;

	if (me->s_type == NET_RAW)
		return -1;
	for (s = sockets; s < sockets + NSOCKET; s++) {
		uint32_t mine = s->src_addr.sa.sin.sin_addr.s_addr;
		if (s != me && s->s_state >= SS_BOUND && s->s_type == me->s_type &&
		    s->s_parent == 0xFF && s->src_addr.sa.sin.sin_port == a->sa.sin.sin_port &&
		    (!mine || !a->sa.sin.sin_addr.s_addr || mine == a->sa.sin.sin_addr.s_addr))
			return s->s_num;
	}
	return -1;
}

static int bind_it(struct socket *s)
{
	int r;

	R.addr = s->src_addr.sa.sin.sin_addr.s_addr;
	R.port = s->src_addr.sa.sin.sin_port;
	r = ask(NET_BIND, s);
	if (r < 0) {
		udata.u_error = r == NET_AGAIN ? ENOBUFS : to_errno(r);
		return -1;
	}
	s->s_state = SS_BOUND;
	return 0;
}

int netproto_autobind(struct socket *s)
{
	static uint16_t next;
	uint16_t n;

	s->src_addr.sa.sin.sin_addr.s_addr = 0;
	if (!next)		/* not the same after each start */
		next = time_us_32();
	for (n = 0; n < 100; n++) {
		next++;
		s->src_addr.sa.sin.sin_port = swap16((uint16_t)(49152 + next % 16384));
		if (netproto_find_local(&s->src_addr) == -1) {
			udata.u_error = 0;
			if (bind_it(s) == 0)
				return 0;
			if (udata.u_error != EADDRINUSE)
				return -1;
		}
	}
	return -1;
}

int netproto_bind(struct socket *s)
{
	struct sockaddr_in *a = &udata.u_net.addrbuf.sa.sin;

	if (udata.u_net.addrlen < 8 || a->sin_family != AF_INET) {
		udata.u_error = EAFNOSUPPORT;
		return 0;
	}
	if (!a->sin_port && s->s_type != NET_RAW) {
		netproto_autobind(s);
		return 0;
	}
	if (s->s_type != NET_RAW && swap16(a->sin_port) < 1024 && esuper())
		return 0;
	s->src_addr.sa.sin.sin_addr = a->sin_addr;
	s->src_addr.sa.sin.sin_port = a->sin_port;
	bind_it(s);
	return 0;
}

int netproto_listen(struct socket *s)
{
	int r = ask(NET_LISTEN, s);

	if (r == 0)
		s->s_state = SS_LISTENING;
	return outcome(r);
}

struct socket *netproto_sockpending(struct socket *s)
{
	struct socket *n = new_socket();

	if (!n)			/* until one is closed */
		return NULL;
	R.arg = n->s_num;
	if (ask(NET_ACCEPT, s) < 0)
		return NULL;
	net_setup(n);
	n->s_type = NET_TCP;
	n->s_class = SOCK_STREAM;
	n->s_protocol = IPPROTO_TCP;
	n->s_parent = s->s_num;
	n->dst_addr.sa.sin.sin_addr.s_addr = R.addr;
	n->dst_addr.sa.sin.sin_port = R.port;
	n->src_addr.sa.sin.sin_addr.s_addr = R.local;
	n->src_addr.sa.sin.sin_port = R.lport;
	return n;
}

int netproto_accept_complete(struct socket *s)
{
	irqflags_t irq = di();

	/* It may have ended already */
	update(s);
	irqrestore(irq);
	memcpy(&udata.u_net.addrbuf, &s->dst_addr, sizeof(struct ksockaddr));
	udata.u_net.addrlen = s->dst_len;
	return 0;
}

int netproto_begin_connect(struct socket *s)
{
	struct sockaddr_in *a = &udata.u_net.addrbuf.sa.sin;
	int r;

	if (udata.u_net.addrlen < 8 || a->sin_family != AF_INET) {
		udata.u_error = EAFNOSUPPORT;
		return 0;
	}
	s->dst_addr.sa.sin.sin_addr = a->sin_addr;
	s->dst_addr.sa.sin.sin_port = a->sin_port;
	R.addr = a->sin_addr.s_addr;
	R.port = a->sin_port;
	/* Before asking, as the answer may come at once */
	s->s_state = SS_CONNECTING;
	r = ask(NET_CONNECT, s);
	if (r < 0) {
		s->s_state = SS_BOUND;
		udata.u_error = r == NET_AGAIN ? ENOBUFS : to_errno(r);
		return 0;
	}
	if (s->s_type != NET_TCP) {
		s->s_state = SS_CONNECTED;
		return 0;
	}
	return 1;
}

int netproto_read(struct socket *s)
{
	int r;

	if (udata.u_count == 0 || (s->s_iflags & SI_SHUTR))
		return 0;
	R.data = udata.u_base;
	R.len = udata.u_count;
	r = ask(NET_RECV, s);
	if (r < 0)
		return outcome(r);
	if (s->s_type == NET_TCP)
		memcpy(&udata.u_net.addrbuf, &s->dst_addr, sizeof(struct ksockaddr));
	else {
		memset(&udata.u_net.addrbuf, 0, sizeof(struct ksockaddr));
		udata.u_net.addrbuf.sa.sin.sin_family = AF_INET;
		udata.u_net.addrbuf.sa.sin.sin_addr.s_addr = R.addr;
		udata.u_net.addrbuf.sa.sin.sin_port = R.port;
	}
	udata.u_net.addrlen = sizeof(struct sockaddr_in);
	udata.u_done += r;
	udata.u_base += r;
	return 0;
}

arg_t netproto_write(struct socket *s, struct ksockaddr *a)
{
	int r;

	if (s->s_type == NET_TCP) {
		if (s->s_state != SS_CONNECTED || (s->s_iflags & SI_SHUTW)) {
			udata.u_error = s->s_state >= SS_CONNECTED ? EPIPE : ENOTCONN;
			if (udata.u_error == EPIPE)
				udata.u_net.sig = SIGPIPE;
			return 0;
		}
	} else {
		if (a != &udata.u_net.addrbuf) {
			if (s->s_state != SS_CONNECTED) {
				udata.u_error = ENOTCONN;
				return 0;
			}
			a = &s->dst_addr;
		}
		R.addr = a->sa.sin.sin_addr.s_addr;
		R.port = a->sa.sin.sin_port;
	}
	R.data = udata.u_base;
	R.len = udata.u_count;
	r = ask(NET_SEND, s);
	if (r < 0)
		return outcome(r);
	udata.u_done += r;
	udata.u_base += r;
	return 0;
}

/* how: 0 no more reading, 1 no more writing, 2 both */
arg_t netproto_shutdown(struct socket *s, uint8_t how)
{
	int r;

	if (how != 0) {
		r = ask(NET_SHUTDOWN, s);
		if (r < 0)
			return outcome(r);
		s->s_iflags |= SI_SHUTW;
	}
	if (how != 1)
		s->s_iflags |= SI_SHUTR;
	return 0;
}

int netproto_close(struct socket *s)
{
	uint_fast8_t i;

	if (s->s_state == SS_UNUSED)
		return 0;
	ask(NET_CLOSE, s);
	s->s_state = SS_UNUSED;
	/* A server may wait for a free socket */
	for (i = 0; i < NSOCKET; i++)
		if (sockets[i].s_state == SS_LISTENING)
			poke(i);
	return 0;
}

void netproto_free(struct socket *s)
{
	netproto_close(s);
}

arg_t netproto_ioctl(struct socket *s, int op, char *data)
{
	struct ifreq ifr;
	struct wifi_status w;
	uint32_t *a = &ifr.ifr_addr.sa.sin.sin_addr.s_addr;

	if (op == SIOCSTTL) {
		R.arg = (uint8_t)(uint32_t)data;
		return outcome(ask(NET_TTL, s)) ? -1 : 0;
	}
	if (uget(data, &ifr, sizeof(ifr)))
		return -1;
	if (op == SIOCGIFNAME ? ifr.ifr_ifindex != 0 : strcmp(ifr.ifr_name, "wlan0")) {
		udata.u_error = ENODEV;
		return -1;
	}
	wifi_get_link(&w);
	switch (op) {
	case SIOCGIFNAME:
		memcpy(ifr.ifr_name, "wlan0", 6);
		break;
	case SIOCGIFINDEX:
		ifr.ifr_ifindex = 0;
		break;
	case SIOCGIFFLAGS:
		ifr.ifr_flags = IFF_BROADCAST | IFF_UP;
		if (w.state == WIFI_UP)
			ifr.ifr_flags |= IFF_RUNNING | IFF_LINKUP;
		break;
	case SIOCGIFADDR:
		*a = w.address;
		goto family;
	case SIOCGIFNETMASK:
		*a = w.netmask;
		goto family;
	case SIOCGIFBRDADDR:
		*a = w.address | ~w.netmask;
		goto family;
	case SIOCGIFGWADDR:
		*a = w.gateway;
	family:
		ifr.ifr_addr.sa.sin.sin_family = AF_INET;
		break;
	case SIOCGIFHWADDR:
		memcpy(ifr.ifr_hwaddr.sa.hw.shw_addr, w.mac, 6);
		ifr.ifr_hwaddr.sa.hw.shw_family = HW_WLAN;
		break;
	case SIOCGIFMTU:
		ifr.ifr_mtu = 1500;
		break;
	default:
		/* DHCP sets all this */
		udata.u_error = EINVAL;
		return -1;
	}
	return uput(&ifr, data, sizeof(ifr));
}

int devnet_line(char *data)
{
	struct net_line l;
	struct socket *s;

	if (uget(data, &l, sizeof(l)))
		return -1;
	for (; l.index < NSOCKET; l.index++) {
		s = sockets + l.index;
		if (s->s_state == SS_UNUSED)
			continue;
		l.kind = s->s_type;
		l.state = s->s_state;
		l.address = s->src_addr.sa.sin.sin_addr.s_addr;
		l.port = s->src_addr.sa.sin.sin_port;
		l.to_address = s->dst_addr.sa.sin.sin_addr.s_addr;
		l.to_port = s->dst_addr.sa.sin.sin_port;
		l.index++;
		return uput(&l, data, sizeof(l));
	}
	udata.u_error = ENOENT;
	return -1;
}

void netdev_init(void)
{
	uint_fast8_t i;

	for (i = 0; i < NSOCKET; i++)
		sockets[i].s_num = i;
}
