#ifndef WIFI_H
#define WIFI_H

/* No kernel headers here or in wifi.c: their names clash with the SDK's */
#include <stdint.h>
#include "pico_ioctl.h"	/* the states and the status */

struct wifi_settings {
	char ssid[33];
	char password[64];
	char country[3];
};

/* On the first core. Returns 0, or -1 if already started. */
extern int wifi_start(const struct wifi_settings *s);
/* Never start it, as its memory is needed for something else. Returns 0, or -1 if it
   was started already. */
extern int wifi_never(void);
extern int wifi_is_given(void);
extern void wifi_get_status(struct wifi_status *s);
extern void wifi_get_link(struct wifi_status *s);	/* only the network, quickly */
extern void wifi_paint_stack(void);	/* before the second core starts */

/* On the second core, all the time */
extern void wifi_poll(void);

#endif
