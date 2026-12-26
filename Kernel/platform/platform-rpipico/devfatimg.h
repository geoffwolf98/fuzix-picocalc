#ifndef DEVFATIMG_H
#define DEVFATIMG_H

#include <blkdev.h>

/* Called once the card behind blk is up. Returns true if this is a card with
   FUZIX images on it, in which case blk is now an image and the card itself is
   no longer reachable. Returns false, with blk untouched, if it is not. */
extern bool fatimg_attach(blkdev_t *blk);

/* A sector of the card itself. Not from interrupts. False: not there */
extern bool fatimg_card_sector(uint32_t lba, uint8_t *buf);

#ifdef CONFIG_WIFI
struct wifi_settings;
/* Reads them from the card. Returns 0 or an error number. Not from interrupts. */
extern int fatimg_wifi_settings(struct wifi_settings *s);
struct ftp_login;
extern int fatimg_ftp_login(struct ftp_login *f);
#endif

#endif
