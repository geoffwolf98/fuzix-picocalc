/* As much of the Pico SDK as wifi.c uses */
#ifndef FAKE_H
#define FAKE_H
#include <stdint.h>
#include <stdbool.h>
#define __dmb()
#define CYW43_COUNTRY(a, b, c) 0
#define CYW43_NO_POWERSAVE_MODE 0
#define cyw43_pm_value(a, b, c, d, e) 0
#define CYW43_AUTH_WPA2_MIXED_PSK 1
#define CYW43_AUTH_OPEN 0
#define CYW43_ITF_STA 0
enum { CYW43_LINK_DOWN, CYW43_LINK_JOIN, CYW43_LINK_NOIP, CYW43_LINK_UP, CYW43_LINK_FAIL = -1, CYW43_LINK_NONET = -2, CYW43_LINK_BADAUTH = -3 };
struct ip { uint32_t addr; };
struct netif { int x; };
extern struct cyw { uint8_t mac[6]; struct netif netif[2]; } cyw43_state;
extern struct ip ip;
#define netif_ip4_netmask(n) (&ip)
#define netif_ip4_gw(n) (&ip)
#define netif_ip4_addr(n) (&ip)
#define dns_getserver(n) (&ip)
#define ip_2_ip4(p) (p)
#define ip4_addr_get_u32(p) ((p)->addr)
#define SNTP_OPMODE_POLL 0
#define sntp_setoperatingmode(x)
#define sntp_enabled() 1
#define sntp_init()
uint32_t time_us_32(void);
int cyw43_arch_init_with_country(uint32_t c);
#define cyw43_arch_enable_sta_mode()
#define cyw43_wifi_pm(a, b)
#define cyw43_arch_poll()
int cyw43_arch_wifi_connect_async(const char *s, const char *p, int a);
int cyw43_tcpip_link_status(struct cyw *c, int i);
int cyw43_wifi_get_rssi(struct cyw *c, int32_t *r);
void cyw43_cb_tcpip_set_link_down(struct cyw *c, int i);
#endif
