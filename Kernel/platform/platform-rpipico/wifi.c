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
#include "wifi.h"

#define PAINT 0x57494649
#define SECOND 1000000

extern uint32_t __StackOneTop[];
extern uint32_t __StackLimit[];		/* where the second core's bank starts */

static struct wifi_settings settings;
static volatile bool wanted;
static volatile uint32_t state;
static volatile uint32_t address;
static volatile int32_t signal_dbm;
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
	if (wanted || (state != WIFI_OFF && state < WIFI_FAILED))
		return -1;
	settings = *s;
	state = WIFI_STARTING;
	__dmb();
	wanted = true;
	return 0;
}

void wifi_get_status(struct wifi_status *s)
{
	uint32_t *p = __StackLimit;
	uint32_t t = net_time;

	while (p < __StackOneTop && *p == PAINT)
		p++;
	s->state = state;
	s->address = address;
	s->signal = signal_dbm;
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
			goto out;
		}
		cyw43_arch_enable_sta_mode();
		/* Without this, answers can take 0.3 s */
		cyw43_wifi_pm(&cyw43_state, cyw43_pm_value(CYW43_NO_POWERSAVE_MODE, 20, 1, 1, 1));
		ready = true;
	}
	state = WIFI_JOINING;
	if (cyw43_arch_wifi_connect_async(settings.ssid,
			settings.password[0] ? settings.password : NULL,
			settings.password[0] ? CYW43_AUTH_WPA2_MIXED_PSK : CYW43_AUTH_OPEN))
		state = WIFI_FAILED;
out:
	/* The chip has it now */
	memset(&settings, 0, sizeof(settings));
}

static void look(void)
{
	int link = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
	uint32_t old = state;
	int32_t rssi;

	switch (link) {
	case CYW43_LINK_UP:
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
	case CYW43_LINK_FAIL:
	case CYW43_LINK_DOWN:
		if (old == WIFI_UP || old == WIFI_NO_ADDRESS)
			state = WIFI_LOST;
		break;
	}
	address = 0;
}

void wifi_poll(void)
{
	static uint32_t last;

	if (wanted) {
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
	}
}
