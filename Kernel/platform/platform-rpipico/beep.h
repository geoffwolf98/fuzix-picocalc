#ifndef BEEP_H
#define BEEP_H

extern int beep_ioctl(int what);
extern void beep_key(void);
extern void beep_tick(void);
extern void beep_network(void);

#endif
