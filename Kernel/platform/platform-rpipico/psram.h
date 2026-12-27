#ifndef PSRAM_H
#define PSRAM_H

#define PSRAM_BLOCK 4096

/* Find the chip and the speed that works. buf is room for two blocks. Returns
   the size in kB, or 0 if there is no chip that can be trusted. */
extern uint32_t psram_init(uint32_t *buf);

/* Copy some bytes, a multiple of 4. Both return a sum of what was in them. The
   address in the PSRAM must be a multiple of 64, or the copy at most 4 bytes. */
extern uint32_t psram_write(uint32_t addr, const uint32_t *from, uint32_t bytes);
extern uint32_t psram_read(uint32_t addr, uint32_t *to, uint32_t bytes);

/* When the processor's clock changes. First keep what is in two places, then find
   what works at the new one, which puts it back. False if nothing does */
#define PSRAM_KEEP 32
extern void psram_keep(uint32_t *keep);
extern bool psram_speed(uint_fast8_t mhz, const uint32_t *keep);
extern bool psram_has(const void *pio, uint_fast8_t sm);

#endif
