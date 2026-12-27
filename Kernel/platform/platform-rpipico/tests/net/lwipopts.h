/* The real ones, with a loopback to talk to */
#include "../../lwipopts.h"
/* Here the loopback keeps every packet in that memory */
enum { DEVICE_MEM_SIZE = MEM_SIZE };
#undef MEM_SIZE
#define MEM_SIZE 64000
#define LWIP_HAVE_LOOPIF 1
#define LWIP_NETIF_LOOPBACK 1
#define LWIP_LOOPBACK_MAX_PBUFS 32
/* For the test of a bad link, core1.c */
struct pbuf;
struct netif;
int lose_some(struct pbuf *p, struct netif *n);
#define LWIP_HOOK_IP4_INPUT(p, n) lose_some(p, n)
