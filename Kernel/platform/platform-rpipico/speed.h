#ifndef SPEED_H
#define SPEED_H

/* The processor's clock: 150 or 200 MHz, 0 to ask. Returns MHz, or -1 */
extern int speed_ioctl(int mhz);

/* The second core calls this where it is not in the middle of anything */
extern void speed_wait_here(void);

#endif
