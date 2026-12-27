#ifndef BEEP_H
#define BEEP_H

extern int beep_ioctl(int what);
extern void beep_key(void);
extern void beep_tick(void);
extern void beep_network(void);
extern int sound_ioctl(const uint8_t *data);
extern void sound_core1(void);

#endif
