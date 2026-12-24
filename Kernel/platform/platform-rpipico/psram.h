#ifndef PSRAM_H
#define PSRAM_H

#define PSRAM_BLOCK 4096

/* Find the chip and the speed that works. buf is room for two blocks. Returns
   the size in kB, or 0 if there is no chip that can be trusted. */
extern uint32_t psram_init(uint32_t *buf);

/* Copy a block. Both return a sum of what was in it. */
extern uint32_t psram_write(uint32_t addr, const uint32_t *from);
extern uint32_t psram_read(uint32_t addr, uint32_t *to);

#endif
