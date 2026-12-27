/* The second processor: lwIP and netcore.c */
#include <stdlib.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <lwip/init.h>
#include <lwip/netif.h>
#include <lwip/timeouts.h>
#include <lwip/memp.h>
#include <lwip/mem.h>
#include <lwip/priv/memp_priv.h>
#include "netcore.h"

volatile int network_up = 1;

uint32_t sys_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
uint32_t time_us_32(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)t.tv_sec * 1000000u + t.tv_nsec / 1000;
}
void tight_loop_contents(void) { sched_yield(); }
void wifi_set_time(uint32_t t) { (void)t; }

/* So that no more is left than on the device */
static volatile int spare = 1;
void little_memory(int on) { spare = !on; while (spare != (on ? 2 : 3)) sched_yield(); }

static void *run(void *x)
{
	void *held = NULL;

	lwip_init();
	for (;;) {
		if (spare == 0) { held = mem_malloc(MEM_SIZE - DEVICE_MEM_SIZE); spare = held ? 2 : 4; }
		if (spare == 1 && held) { mem_free(held); held = NULL; spare = 3; }
		net_service(network_up);
		sys_check_timeouts();
		netif_poll_all();
		sched_yield();
	}
	return x;
}
void start_core1(void)
{
	pthread_t t;
	pthread_create(&t, NULL, run, NULL);
}

/* A bad link: one packet in so many is lost on the way */
static volatile int lose;
int lost_packets;
int lose_some(struct pbuf *p, struct netif *n)
{
	(void)n;
	if (!lose || rand() % lose)
		return 0;
	lost_packets++;
	pbuf_free(p);
	return 1;
}
void bad_link(int one_in) { lose = one_in; }
