#ifndef SYSRQ_H
#define SYSRQ_H

/*
 *	Emergency keys, and a look at a kernel that has stopped. See sysrq.c
 */
#include <stdint.h>
#include <stdbool.h>

struct exception_frame;

/* From the keyboard driver, in the timer interrupt. state: 1 pressed, 2 held, 3 let
   go. True if the key was for us. */
extern bool sysrq_key(uint_fast8_t state, uint_fast8_t key, bool ctrl, bool shift);
/* Any doubt about which keys are down */
extern void sysrq_let_go(void);
/* At each tick, after the keyboard */
extern void sysrq_tick(void);

/* What a key asked for. SHOW is done by the next PendSV, the others by sysrq_work() */
#define SYSRQ_SAVE	1
#define SYSRQ_RESTART	2
extern volatile uint8_t sysrq_todo;
extern volatile uint8_t sysrq_show;

/* Only where no disk transfer can be going on, on a stack of the kernel */
extern void sysrq_work(void);
/* What is the kernel doing? */
extern void sysrq_report(struct exception_frame *eh);

/* The first core, once. Before the first tick */
extern void sysrq_init(void);
/* At the start of each tick */
extern void sysrq_count(void);
/* The second core, all the time: does the first one still tick? */
extern void sysrq_watch(void);

#endif
