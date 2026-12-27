/* Sockets for programs, the half with lwIP. See netcore.h */
#include <string.h>
#include <lwip/tcp.h>
#include <lwip/udp.h>
#include <lwip/raw.h>
#include <lwip/icmp.h>
#include <lwip/priv/tcp_priv.h>
#include "netcore.h"
#ifdef NET_TEST
#define __dmb() __sync_synchronize()
#else
#include <hardware/sync.h>
#endif

#define WAITING 4		/* connections or datagrams kept until asked for */
#define CONNS (NET_SOCKETS + WAITING)
/* What may wait to be sent, of all connections together. The rest of lwIP's
   memory (MEM_SIZE) is for the headers and for answers: without those nothing
   would get sent, and nothing would come free. */
#define SEND_ROOM 8500

struct datagram {
	struct pbuf *p;
	uint32_t addr;
	uint16_t port;
};

struct conn {
	uint8_t used;
	uint8_t kind;
	uint8_t eof;
	uint8_t connected;
	uint8_t shut;		/* nothing more is to be sent */
	uint8_t no_mem;		/* lwIP refused to take more: wait before the next try */
	uint8_t listening;
	int8_t sock;		/* -1 while it waits to be accepted */
	int8_t error;
	uint8_t told;		/* the program knows about the error */
	uint32_t born;		/* so that they are accepted in turn */
	struct conn *parent;	/* what it waits for */
	union {
		struct tcp_pcb *tcp;
		struct udp_pcb *udp;
		struct raw_pcb *raw;
		void *any;
	} pcb;			/* gone after an error */
	struct pbuf *rx;	/* TCP: what is still to be read */
	uint16_t rx_done;	/* of the first of those */
	struct datagram q[WAITING];
};

struct net_request net_request;
struct net_state net_state[NET_SOCKETS];
static struct conn conns[CONNS];
static struct conn *of_sock[NET_SOCKETS];

static void tell(struct conn *c)
{
	struct net_state *s;

	if (c->sock < 0)
		return;
	s = &net_state[c->sock];
	s->error = c->error;
	s->flags = (c->connected ? NET_CONNECTED : 0) | (c->eof ? NET_EOF : 0) |
		(c->error ? NET_DEAD : 0);
	__dmb();
	s->changes++;
}

static int from_err(err_t e)
{
	switch (e) {
	case ERR_OK: return 0;
	case ERR_MEM:
	case ERR_BUF: return NET_NOMEM;
	case ERR_USE: return NET_INUSE;
	case ERR_RTE: return NET_NOROUTE;
	case ERR_RST: return NET_RESET;
	case ERR_ABRT: return NET_TIMEOUT;
	case ERR_CONN:
	case ERR_CLSD: return NET_NOTCONN;
	}
	return NET_INVALID;
}

static struct conn *new_conn(int kind)
{
	static uint32_t births;
	struct conn *c;

	for (c = conns; c < conns + CONNS; c++)
		if (!c->used) {
			memset(c, 0, sizeof(*c));
			c->used = 1;
			c->kind = kind;
			c->sock = -1;
			c->born = births++;
			return c;
		}
	return NULL;
}

static void drop_data(struct conn *c)
{
	int i;

	if (c->rx)
		pbuf_free(c->rx);
	c->rx = NULL;
	for (i = 0; i < WAITING; i++) {
		if (c->q[i].p)
			pbuf_free(c->q[i].p);
		c->q[i].p = NULL;
	}
}

/* From lwIP */

static err_t tcp_got(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	struct conn *c = arg;

	(void)pcb;
	(void)err;
	if (!p)
		c->eof = 1;
	else if (c->rx)
		pbuf_cat(c->rx, p);
	else
		c->rx = p;
	tell(c);
	return ERR_OK;
}

static err_t tcp_went(void *arg, struct tcp_pcb *pcb, u16_t len)
{
	(void)pcb;
	(void)len;
	((struct conn *)arg)->no_mem = 0;
	tell(arg);
	return ERR_OK;
}

/* Twice a second: memory may have run out, with nothing on its way to call
   tcp_went() */
static err_t tcp_now_and_then(void *arg, struct tcp_pcb *pcb)
{
	tcp_output(pcb);
	((struct conn *)arg)->no_mem = 0;
	tell(arg);
	return ERR_OK;
}

/* lwIP has freed the pcb already */
static void tcp_failed(void *arg, err_t err)
{
	struct conn *c = arg;

	if (!c)
		return;
	c->pcb.any = NULL;
	if (c->sock < 0) {	/* nobody has seen it */
		drop_data(c);
		c->used = 0;
		return;
	}
	c->eof = 1;
	c->error = err == ERR_RST && !c->connected ? NET_REFUSED : from_err(err);
	tell(c);
}

static err_t tcp_joined(void *arg, struct tcp_pcb *pcb, err_t err)
{
	struct conn *c = arg;

	(void)pcb;
	(void)err;
	c->connected = 1;
	tell(c);
	return ERR_OK;
}

static void set_callbacks(struct conn *c)
{
	struct tcp_pcb *pcb = c->pcb.tcp;

	tcp_arg(pcb, c);
	tcp_err(pcb, tcp_failed);
	tcp_recv(pcb, tcp_got);
	tcp_sent(pcb, tcp_went);
	tcp_poll(pcb, tcp_now_and_then, 1);
	tcp_nagle_disable(pcb);	/* a key goes out at once, also if the last one got lost */
}

static err_t tcp_visitor(void *arg, struct tcp_pcb *pcb, err_t err)
{
	struct conn *l = arg, *c;
	int n = 0;

	if (err != ERR_OK || !pcb)
		return ERR_VAL;
	for (c = conns; c < conns + CONNS; c++)
		if (c->used && c->parent == l)
			n++;
	c = n < WAITING ? new_conn(NET_TCP) : NULL;
	if (!c) {
		tcp_abort(pcb);
		return ERR_ABRT;
	}
	c->parent = l;
	c->connected = 1;
	c->pcb.tcp = pcb;
	set_callbacks(c);
	tell(l);
	return ERR_OK;
}

static void keep(struct conn *c, struct pbuf *p, const ip_addr_t *addr, uint16_t port)
{
	int i;

	for (i = 0; i < WAITING; i++)
		if (!c->q[i].p) {
			c->q[i].p = p;
			c->q[i].addr = ip4_addr_get_u32(ip_2_ip4(addr));
			c->q[i].port = lwip_htons(port);
			tell(c);
			return;
		}
	pbuf_free(p);		/* no room, as if it got lost */
}

static void udp_got(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
	(void)pcb;
	keep(arg, p, addr, port);
}

/* With its IP header. Each raw socket gets its own copy, and lwIP goes on to
   deal with the packet. */
static u8_t raw_got(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *addr)
{
	uint8_t first = pbuf_get_at(p, 0);

	(void)pcb;
	/* lwIP answers the others' pings */
	if (pbuf_get_at(p, (first & 15) * 4) != ICMP_ECHO) {
		p = pbuf_clone(PBUF_RAW, PBUF_RAM, p);
		if (p)
			keep(arg, p, addr, 0);
	}
	return 0;
}

/* Asked by the first core */

static void address(ip_addr_t *a, uint32_t addr)
{
	ip_addr_set_ip4_u32(a, addr);
}

static int do_open(struct net_request *r)
{
	struct conn *c = new_conn(r->arg);

	if (!c)
		return NET_NOMEM;
	switch (r->arg) {
	case NET_TCP:
		c->pcb.tcp = tcp_new_ip_type(IPADDR_TYPE_V4);
		if (c->pcb.tcp) {
			set_callbacks(c);
			/* A server that starts again gets its port back */
			ip_set_option(c->pcb.tcp, SOF_REUSEADDR);
			ip_set_option(c->pcb.tcp, SOF_KEEPALIVE);
		}
		break;
	case NET_UDP:
		c->pcb.udp = udp_new_ip_type(IPADDR_TYPE_V4);
		if (c->pcb.udp) {
			udp_recv(c->pcb.udp, udp_got, c);
			ip_set_option(c->pcb.udp, SOF_BROADCAST);
		}
		break;
	case NET_RAW:
		c->pcb.raw = raw_new_ip_type(IPADDR_TYPE_V4, IP_PROTO_ICMP);
		if (c->pcb.raw)
			raw_recv(c->pcb.raw, raw_got, c);
		break;
	}
	if (!c->pcb.any) {
		c->used = 0;
		return NET_NOMEM;
	}
	c->sock = r->sock;
	of_sock[r->sock] = c;
	tell(c);
	return 0;
}

static int do_bind(struct conn *c, struct net_request *r)
{
	ip_addr_t a;

	address(&a, r->addr);
	if (c->kind == NET_TCP)
		return from_err(tcp_bind(c->pcb.tcp, &a, lwip_ntohs(r->port)));
	if (c->kind == NET_UDP)
		return from_err(udp_bind(c->pcb.udp, &a, lwip_ntohs(r->port)));
	return from_err(raw_bind(c->pcb.raw, &a));
}

static int do_listen(struct conn *c)
{
	struct tcp_pcb *l;

	if (c->kind != NET_TCP || c->listening)
		return NET_INVALID;
	/* A listening one knows none of these */
	tcp_poll(c->pcb.tcp, NULL, 0);
	l = tcp_listen_with_backlog(c->pcb.tcp, WAITING);
	if (!l) {
		set_callbacks(c);
		return NET_NOMEM;
	}
	c->pcb.tcp = l;
	c->listening = 1;
	tcp_arg(l, c);
	tcp_accept(l, tcp_visitor);
	return 0;
}

static int do_accept(struct conn *l, struct net_request *r)
{
	struct conn *c, *first = NULL;

	for (c = conns; c < conns + CONNS; c++)
		if (c->used && c->parent == l && (!first || (int32_t)(c->born - first->born) < 0))
			first = c;
	if (!first)
		return NET_AGAIN;
	first->parent = NULL;
	first->sock = r->arg;
	of_sock[r->arg] = first;
	r->addr = ip4_addr_get_u32(ip_2_ip4(&first->pcb.tcp->remote_ip));
	r->port = lwip_htons(first->pcb.tcp->remote_port);
	r->local = ip4_addr_get_u32(ip_2_ip4(&first->pcb.tcp->local_ip));
	r->lport = lwip_htons(first->pcb.tcp->local_port);
	tell(first);
	return 0;
}

static int do_connect(struct conn *c, struct net_request *r)
{
	ip_addr_t a;
	err_t e;

	address(&a, r->addr);
	if (c->kind == NET_TCP)
		e = tcp_connect(c->pcb.tcp, &a, lwip_ntohs(r->port), tcp_joined);
	else {
		if (c->kind == NET_UDP)
			e = udp_connect(c->pcb.udp, &a, lwip_ntohs(r->port));
		else
			e = raw_connect(c->pcb.raw, &a);
		if (e == ERR_OK)
			c->connected = 1;
	}
	return from_err(e);
}

static uint32_t send_room(void)
{
	struct tcp_pcb *p;
	uint32_t used = 0;

	for (p = tcp_active_pcbs; p; p = p->next)
		used += TCP_SND_BUF - p->snd_buf;
	return used < SEND_ROOM ? SEND_ROOM - used : 0;
}

static int do_send(struct conn *c, struct net_request *r)
{
	uint32_t n = r->len;
	struct pbuf *p;
	ip_addr_t a;
	err_t e;

	if (c->kind == NET_TCP) {
		struct tcp_pcb *pcb = c->pcb.tcp;

		if (c->shut)
			return NET_NOTCONN;
		if (n > tcp_sndbuf(pcb))
			n = tcp_sndbuf(pcb);
		if (n > send_room())
			n = send_room();
		while (n) {
			e = tcp_write(pcb, r->data, n, TCP_WRITE_FLAG_COPY);
			if (e == ERR_OK)
				break;
			if (e != ERR_MEM)
				return from_err(e);
			n /= 2;		/* maybe there is room for less */
		}
		tcp_output(pcb);
		if (n || !r->len)
			return n;
		/* do_ready() has to say the same, or who asks it tries for ever */
		c->no_mem = 1;
		return NET_AGAIN;
	}
	if (n > 1472)
		return NET_TOOBIG;
	p = pbuf_alloc(c->kind == NET_UDP ? PBUF_TRANSPORT : PBUF_IP, n, PBUF_RAM);
	if (!p)
		return NET_NOMEM;
	pbuf_take(p, r->data, n);
	address(&a, r->addr);
	if (c->kind == NET_UDP)
		e = udp_sendto(c->pcb.udp, p, &a, lwip_ntohs(r->port));
	else
		e = raw_sendto(c->pcb.raw, p, &a);
	pbuf_free(p);
	return e == ERR_OK ? (int)n : from_err(e);
}

static int tcp_take(struct conn *c, struct net_request *r)
{
	uint32_t n = 0;

	while (c->rx && n < r->len) {
		struct pbuf *p = c->rx;
		uint32_t some = p->len - c->rx_done;

		if (some > r->len - n)
			some = r->len - n;
		memcpy(r->data + n, (uint8_t *)p->payload + c->rx_done, some);
		n += some;
		c->rx_done += some;
		if (c->rx_done == p->len) {
			c->rx = p->next;
			if (c->rx)
				pbuf_ref(c->rx);
			pbuf_free(p);
			c->rx_done = 0;
		}
	}
	if (n) {
		if (c->pcb.tcp)
			tcp_recved(c->pcb.tcp, n);
		return n;
	}
	if (c->error && !c->told) {	/* only after all that did arrive */
		c->told = 1;
		return c->error;
	}
	return c->eof ? 0 : NET_AGAIN;
}

static int do_recv(struct conn *c, struct net_request *r)
{
	struct datagram d = c->q[0];
	int n;

	if (c->kind == NET_TCP)
		return tcp_take(c, r);
	if (!d.p)
		return NET_AGAIN;
	memmove(c->q, c->q + 1, (WAITING - 1) * sizeof(d));
	c->q[WAITING - 1].p = NULL;
	n = pbuf_copy_partial(d.p, r->data, r->len, 0);
	pbuf_free(d.p);		/* the rest of it is lost */
	r->addr = d.addr;
	r->port = d.port;
	return n;
}

/* What would not have to wait */
static int do_ready(struct conn *c)
{
	struct conn *v;

	if (c->kind != NET_TCP)
		return NET_CAN_WRITE | (c->q[0].p ? NET_CAN_READ : 0);
	if (c->listening) {
		for (v = conns; v < conns + CONNS; v++)
			if (v->used && v->parent == c)
				return NET_CAN_READ;
		return 0;
	}
	if (c->error)
		return NET_CAN_READ | NET_CAN_WRITE;
	if (!c->connected)
		return 0;
	return (c->rx || c->eof ? NET_CAN_READ : 0) |
		(c->shut || (!c->no_mem && tcp_sndbuf(c->pcb.tcp) && send_room() &&
		tcp_sndqueuelen(c->pcb.tcp) < TCP_SND_QUEUELEN - 1) ? NET_CAN_WRITE : 0);
}

static void close_tcp(struct conn *c)
{
	struct tcp_pcb *pcb = c->pcb.tcp;

	if (pcb) {
		/* lwIP sends what is left, and closes, without us */
		tcp_arg(pcb, NULL);
		if (!c->listening) {
			tcp_err(pcb, NULL);
			tcp_recv(pcb, NULL);
			tcp_sent(pcb, NULL);
			tcp_poll(pcb, NULL, 0);
		}
		if (tcp_close(pcb) != ERR_OK)
			tcp_abort(pcb);
	}
	drop_data(c);
	c->used = 0;
}

static int do_close(struct conn *c)
{
	struct conn *v;

	if (c->sock >= 0)
		of_sock[c->sock] = NULL;
	if (c->kind == NET_TCP) {
		for (v = conns; v < conns + CONNS; v++)
			if (v->used && v->parent == c)
				close_tcp(v);
		close_tcp(c);
		return 0;
	}
	if (c->kind == NET_UDP)
		udp_remove(c->pcb.udp);
	else
		raw_remove(c->pcb.raw);
	drop_data(c);
	c->used = 0;
	return 0;
}

static int do_shutdown(struct conn *c)
{
	if (c->kind != NET_TCP || !c->connected)
		return NET_NOTCONN;
	if (c->shut)
		return 0;
	if (tcp_shutdown(c->pcb.tcp, 0, 1) != ERR_OK)
		return NET_AGAIN;
	c->shut = 1;
	return 0;
}

static int serve(struct net_request *r, int up)
{
	struct conn *c;

	if (r->op == NET_OPEN)
		return up ? do_open(r) : NET_DOWN;
	c = of_sock[r->sock];
	if (!c)
		return NET_INVALID;
	if (r->op == NET_CLOSE)
		return do_close(c);
	if (r->op == NET_RECV)
		return do_recv(c, r);
	if (!c->pcb.any)
		return c->error ? c->error : NET_NOTCONN;
	switch (r->op) {
	case NET_BIND: return do_bind(c, r);
	case NET_LISTEN: return do_listen(c);
	case NET_ACCEPT: return do_accept(c, r);
	case NET_CONNECT: return do_connect(c, r);
	case NET_SEND: return do_send(c, r);
	case NET_SHUTDOWN: return do_shutdown(c);
	case NET_READY: return do_ready(c);
	case NET_TTL:
		((struct ip_pcb *)c->pcb.any)->ttl = r->arg;
		return 0;
	}
	return NET_INVALID;
}

void net_service(int up)
{
	if (net_request.op == NET_IDLE)
		return;
	__dmb();
	net_request.result = serve(&net_request, up);
	__dmb();
	net_request.op = NET_IDLE;
}
