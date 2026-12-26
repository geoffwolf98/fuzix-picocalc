/* What devnet.c has from the Pico SDK */
#include <stdint.h>
#define __dmb() __sync_synchronize()
extern void tight_loop_contents(void);
extern uint32_t time_us_32(void);
