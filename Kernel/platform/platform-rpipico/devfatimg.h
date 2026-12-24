#ifndef DEVFATIMG_H
#define DEVFATIMG_H

#include <blkdev.h>

/* Called once the card behind blk is up. Returns true if this is a card with
   FUZIX images on it, in which case blk is now an image and the card itself is
   no longer reachable. Returns false, with blk untouched, if it is not. */
extern bool fatimg_attach(blkdev_t *blk);

#endif
