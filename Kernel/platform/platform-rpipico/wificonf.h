#ifndef WIFICONF_H
#define WIFICONF_H
#include "wifi.h"

#define WIFICONF_FILE "config_ftp.conf"	/* in the root of the card */

/* Reads ssid=, password= and country= from text. Returns 0, or -1 if there is
   no usable network in it. No kernel dependencies, see tests/. */
extern int wificonf_parse(const char *text, int len, struct wifi_settings *s);
/* The same for ftp_user= and ftp_password=. Both have to be there. */
extern int ftpconf_parse(const char *text, int len, struct ftp_login *f);

#endif
