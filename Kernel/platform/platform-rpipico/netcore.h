#ifndef NETCORE_H
#define NETCORE_H

/*
 * Between the two halves of the network: devnet.c is in the kernel, on the
 * first core. netcore.c has lwIP, on the second. The first core asks, and waits
 * for the answer, which never takes long: nothing here waits for the network.
 * What happens later is told in net_state[].
 *
 * No kernel headers here or in netcore.c: their names clash with lwIP's.
 */
#include <stdint.h>

#define NET_SOCKETS 12		/* NSOCKET in config.h */

/* Kinds of socket */
#define NET_TCP 0
#define NET_UDP 1
#define NET_RAW 2		/* ICMP */

enum {
	NET_IDLE, NET_OPEN, NET_BIND, NET_LISTEN, NET_ACCEPT, NET_CONNECT,
	NET_SEND, NET_RECV, NET_SHUTDOWN, NET_CLOSE, NET_TTL, NET_READY
};

/* Results below 0 */
#define NET_AGAIN (-1)		/* wait until net_state changes */
#define NET_NOMEM (-2)
#define NET_INUSE (-3)
#define NET_REFUSED (-4)
#define NET_RESET (-5)
#define NET_TIMEOUT (-6)
#define NET_NOROUTE (-7)
#define NET_NOTCONN (-8)
#define NET_DOWN (-9)
#define NET_INVALID (-10)
#define NET_TOOBIG (-11)

/* Addresses and ports are in network order */
struct net_request {
	volatile uint32_t op;	/* NET_IDLE when it is done */
	uint32_t sock;
	uint32_t arg;		/* kind, the new socket for ACCEPT, how for SHUTDOWN, or TTL */
	uint32_t addr, local;
	uint16_t port, lport;
	uint8_t *data;
	uint32_t len;
	int result;
};

/* Results of NET_READY */
#define NET_CAN_READ 1		/* or accept, or learn of an error */
#define NET_CAN_WRITE 2

#define NET_CONNECTED 1
#define NET_EOF 2
#define NET_DEAD 4		/* reset, refused or timed out: see error */

struct net_state {
	volatile uint8_t changes; /* one more each time something happened */
	volatile uint8_t flags;
	volatile int8_t error;
};

extern struct net_request net_request;
extern struct net_state net_state[NET_SOCKETS];

/* On the second core, all the time. up: there is a network */
extern void net_service(int up);

#endif
