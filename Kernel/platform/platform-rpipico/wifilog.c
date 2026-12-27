/* A line in the log when the network goes and when it is back. Called often, from
   the timer interrupt. No kernel headers, so that the tests can use it */
#include "wifilog.h"

extern void log_text(const char *p, int max);
extern void log_num(unsigned n);
extern void log_when(uint32_t seconds);

static void line(const char *what, uint32_t now, int32_t signal)
{
	log_text("Wi-Fi: ", 99);
	log_text(what, 99);
	log_when(now);
	log_text(", signal ", 99);
	if (signal < 0) {
		log_text("-", 1);
		signal = -signal;
	}
	log_num(signal);
	log_text(" dBm", 99);
}

/* now is in seconds since the start */
void wifi_log(const struct wifi_status *w, uint32_t now)
{
	static uint8_t up, before;
	static uint32_t since;

	if (w->state == WIFI_UP && !up) {
		up = 1;
		line(before ? "back" : "joined", now, w->signal);
		if (before) {
			log_text(", was away for ", 99);
			log_num(now - since);
			log_text(" s", 99);
		}
		before = 1;
		log_text("\n", 1);
	} else if (w->state != WIFI_UP && up) {
		up = 0;
		since = now;
		line("lost", now, w->signal);
		log_text("\n", 1);
	}
}
