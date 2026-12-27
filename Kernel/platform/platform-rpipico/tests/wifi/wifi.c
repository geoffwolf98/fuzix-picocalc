/* wifi.c against a chip that loses the network */
#include <stdio.h>
#include <string.h>
#include "wifi.h"
#include "fake.h"
struct cyw cyw43_state; struct ip ip = { 5 };
uint32_t __StackOneTop[1], __StackLimit[1];
static uint32_t now = 0xFFF00000u;	/* the clock wraps on the way */
static int link, joins, bad, refuse;
uint32_t time_us_32(void) { return now; }
int cyw43_arch_init_with_country(uint32_t c) { return 0; }
int cyw43_arch_wifi_connect_async(const char *s, const char *p, int a) {
	joins++; if (strcmp(s, "home") || strcmp(p, "12345678") || a != 1) { bad++; puts("FAIL  settings"); }
	return refuse; }
int cyw43_tcpip_link_status(struct cyw *c, int i) { return link; }
int cyw43_wifi_get_rssi(struct cyw *c, int32_t *r) { *r = -80; return 0; }
void cyw43_cb_tcpip_set_link_down(struct cyw *c, int i) { if (link > 0) link = CYW43_LINK_JOIN; }
void net_service(int up) {}
static struct wifi_status s;
#include "wifilog.h"
static char text[2000]; static uint32_t secs;
void log_text(const char *p, int max) { strncat(text, p, max); }
void log_num(unsigned n) { sprintf(text + strlen(text), "%u", n); }
void log_when(uint32_t s) { sprintf(text + strlen(text), ", %u:%02u:%02u after the start", s / 3600, s / 60 % 60, s % 60); }
static int run(int seconds) { int j = joins, i; for (i = 0; i < seconds * 10; i++) { now += 100001; wifi_poll(); wifi_get_link(&s); wifi_log(&s, secs + i / 10); } secs += seconds; wifi_get_link(&s); return joins - j; }
#define OK(c) do { if (!(c)) { bad++; printf("FAIL  line %d: %s, state %d, joins %d\n", __LINE__, #c, (int)s.state, joins); } } while (0)
int main(void) {
	struct wifi_settings w = { "home", "12345678", "GB" };
	int n, i;
	OK(run(5) == 0 && s.state == WIFI_OFF);
	OK(wifi_start(&w) == 0 && wifi_start(&w) == -1);
	link = CYW43_LINK_NONET; n = run(10); OK(n == 1 && s.state == WIFI_NOT_FOUND);
	n = run(30); OK(n >= 1 && n <= 3);		/* goes on trying */
	n = run(600); OK(n >= 9 && n <= 14);		/* but not too often */
	link = CYW43_LINK_UP; OK(run(600) == 0 && s.state == WIFI_UP && s.address == 5);
	link = CYW43_LINK_JOIN; OK(run(3) == 0 && s.state == WIFI_LOST && s.address == 0);
	n = run(5); OK(n == 1 && s.state == WIFI_JOINING);
	link = CYW43_LINK_NOIP; OK(run(20) == 0 && s.state == WIFI_NO_ADDRESS); n = run(30); OK(n == 1 || n == 2);
	link = CYW43_LINK_UP; run(3); OK(s.state == WIFI_UP);
	link = CYW43_LINK_DOWN; run(3); OK(s.state == WIFI_LOST); refuse = 1; n = run(60); OK(n >= 3); refuse = 0;
	link = CYW43_LINK_BADAUTH; n = run(40); OK(n >= 1); OK(wifi_start(&w) == 0); OK(run(1) == 1);
	link = CYW43_LINK_UP; run(2); OK(s.state == WIFI_UP && wifi_start(&w) == -1);
	OK(!strncmp(text, "Wi-Fi: joined, 0:", 17) && strstr(text, "signal -80 dBm\nWi-Fi: lost, 0:"));
	OK(strstr(text, " dBm, was away for "));
	for (n = 0, i = 0; text[i]; i++) n += text[i] == '\n';
	OK(n == 5);	/* joined, lost, back, lost, back */
	if (bad) puts(text);
	printf("wifi: %d bad\n", bad); return bad != 0; }
