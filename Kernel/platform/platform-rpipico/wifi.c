/*
 * The Wi-Fi chip of the Pico 2 W, with lwIP. Everything here that touches
 * either of them runs on the second core, in turn with USB. The first core
 * only leaves a request, and reads the status.
 */
#include <string.h>
#include <pico/stdlib.h>
#include <pico/cyw43_arch.h>
#include <hardware/sync.h>
#include <lwip/netif.h>
#include <lwip/apps/sntp.h>
#include <lwip/dns.h>
#include "wifi.h"
#include "netcore.h"

#define PAINT 0x57494649
#define SECOND 1000000

extern uint32_t __StackOneTop[];
extern uint32_t __StackLimit[];		/* where the second core's bank starts */

static struct wifi_settings asked;	/* the first core's, until wanted */
static struct wifi_settings settings;	/* kept, to join again */
static volatile bool wanted;
static bool given;		/* the first core's: see wifi_never() */
static volatile uint32_t state;
static volatile uint32_t address;
static volatile int32_t signal_dbm;
static volatile uint32_t netmask, gateway, names[2];
/* The time that came from the network, and when it came */
static volatile uint32_t net_time, net_time_at;

void wifi_paint_stack(void)
{
	uint32_t *p;

	for (p = __StackLimit; p < __StackOneTop; p++)
		*p = PAINT;
}

int wifi_start(const struct wifi_settings *s)
{
	if (given || wanted || (state != WIFI_OFF && state < WIFI_FAILED))
		return -1;
	asked = *s;
	state = WIFI_STARTING;
	__dmb();
	wanted = true;
	return 0;
}

/* From here on nothing may touch what is named in ld/section_copy_to_ram_data.incl. The
   second core only does so once it is started, and has no sockets before that. */
int wifi_never(void)
{
	if (wanted || state != WIFI_OFF)
		return -1;
	given = true;
	return 0;
}

int wifi_is_given(void)
{
	return given;
}

void wifi_get_link(struct wifi_status *s)
{
	s->state = state;
	s->signal = signal_dbm;
	s->address = address;
	s->netmask = netmask;
	s->gateway = gateway;
	s->names[0] = names[0];
	s->names[1] = names[1];
	if (given)
		memset(s->mac, 0, 6);
	else
		memcpy(s->mac, cyw43_state.mac, 6);
	s->given = given;
	s->spare = 0;
}

void wifi_get_status(struct wifi_status *s)
{
	uint32_t *p = __StackLimit;
	uint32_t t = net_time;

	while (p < __StackOneTop && *p == PAINT)
		p++;
	wifi_get_link(s);
	s->time = t ? t + (time_us_32() - net_time_at) / SECOND : 0;
	s->stack_free = (p - __StackLimit) * 4;
}

/* From lwIP, see lwipopts.h */
void wifi_set_time(uint32_t seconds)
{
	net_time = 0;
	__dmb();
	net_time_at = time_us_32();
	__dmb();
	net_time = seconds;
}

static void join(void)
{
	static bool ready;
	uint32_t country = CYW43_COUNTRY(settings.country[0], settings.country[1], 0);

	if (!ready) {
		if (cyw43_arch_init_with_country(country)) {
			state = WIFI_FAILED;
			return;
		}
		cyw43_arch_enable_sta_mode();
		/* Without this, answers can take 0.3 s */
		cyw43_wifi_pm(&cyw43_state, cyw43_pm_value(CYW43_NO_POWERSAVE_MODE, 20, 1, 1, 1));
		ready = true;
	}
	/* What is left of the last time would look like a connection */
	cyw43_cb_tcpip_set_link_down(&cyw43_state, CYW43_ITF_STA);
	state = WIFI_JOINING;
	if (cyw43_arch_wifi_connect_async(settings.ssid,
			settings.password[0] ? settings.password : NULL,
			settings.password[0] ? CYW43_AUTH_WPA2_MIXED_PSK : CYW43_AUTH_OPEN))
		state = WIFI_LOST;	/* retry() goes on */
}

static void look(void)
{
	int link = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
	uint32_t old = state;
	int32_t rssi;

	switch (link) {
	case CYW43_LINK_UP:
		names[0] = ip4_addr_get_u32(ip_2_ip4(dns_getserver(0)));
		names[1] = ip4_addr_get_u32(ip_2_ip4(dns_getserver(1)));
		netmask = netif_ip4_netmask(&cyw43_state.netif[CYW43_ITF_STA])->addr;
		gateway = netif_ip4_gw(&cyw43_state.netif[CYW43_ITF_STA])->addr;
		address = netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA])->addr;
		if (cyw43_wifi_get_rssi(&cyw43_state, &rssi) == 0)
			signal_dbm = rssi;
		state = WIFI_UP;
		if (old != WIFI_UP && !sntp_enabled()) {
			sntp_setoperatingmode(SNTP_OPMODE_POLL);
			sntp_init();
		}
		return;
	case CYW43_LINK_NOIP:
		state = WIFI_NO_ADDRESS;
		break;
	case CYW43_LINK_NONET:
		state = WIFI_NOT_FOUND;
		break;
	case CYW43_LINK_BADAUTH:
		state = WIFI_BAD_PASSWORD;
		break;
	case CYW43_LINK_JOIN:	/* also when the signal has gone */
	case CYW43_LINK_FAIL:
	case CYW43_LINK_DOWN:
		if (old == WIFI_UP || old == WIFI_NO_ADDRESS)
			state = WIFI_LOST;
		break;
	}
	address = 0;
}

/* Once a second. The chip does not always join again on its own. */
static void retry(void)
{
	static uint32_t waited, tries;
	static bool been_up;
	uint32_t limit;

	if (state == WIFI_UP) {
		been_up = true;
		waited = tries = 0;
		return;
	}
	if (state == WIFI_LOST && !tries)
		limit = 5;
	else if (state == WIFI_NO_ADDRESS)
		limit = 30;
	/* With a weak signal a good password can fail, too */
	else if (tries > 4 || (state == WIFI_BAD_PASSWORD && !been_up))
		limit = 60;
	else
		limit = 15;
	if (++waited < limit)
		return;
	waited = 0;
	tries++;
	join();
}

void wifi_poll(void)
{
	static uint32_t last;

	net_service(state == WIFI_UP);

	if (wanted) {
		settings = asked;
		join();
		__dmb();
		wanted = false;
	}
	if (state < WIFI_JOINING || state == WIFI_FAILED)
		return;
	cyw43_arch_poll();
	if (time_us_32() - last > SECOND) {
		last = time_us_32();
		look();
		retry();
	}
}
