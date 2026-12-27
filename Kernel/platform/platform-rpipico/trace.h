#ifndef TRACE_H
#define TRACE_H

extern uint16_t tracer;		/* the process that wants to know, usually 0 */
extern void trace_enter(void);		/* a system call, before and after */
extern void trace_leave(void);
extern void trace_signal(uint8_t sig);
extern int trace_ioctl(uint16_t request, char *data);
/* Reads whole words of the udata of any process, in memory or not (swapper.c) */
extern int peek_udata(ptptr p, uint32_t at, uint32_t *to, uint32_t bytes);

#endif
