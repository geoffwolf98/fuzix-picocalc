#ifndef PREEMPT_H
#define PREEMPT_H

extern void preempt_init(void);
extern void preempt_tick(void);
extern void kill_foreground(uint_fast8_t minor);

#endif
