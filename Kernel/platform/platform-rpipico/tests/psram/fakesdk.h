/* What the driver needs of the Pico SDK: see chip.c */
#ifndef PIO_H
#define PIO_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
typedef unsigned int uint;
typedef unsigned uint_fast;
typedef struct { uint32_t fstat, instr_mem[32], input_sync_bypass; } pio_hw_t;
typedef pio_hw_t *PIO;
typedef struct { int wrap_target, wrap, divider; } pio_sm_config;
struct pio_program { const uint16_t *instructions; uint8_t length; int8_t origin; uint8_t pio_version; uint32_t used_gpio_ranges; };
typedef struct pio_program pio_program_t;
#define __pio_const const
extern pio_hw_t pio_hw;
#define pio1 (&pio_hw)
static inline pio_sm_config pio_get_default_sm_config(void) { pio_sm_config c = {0}; return c; }
static inline void sm_config_set_wrap(pio_sm_config *c, uint t, uint w) { c->wrap_target = t; c->wrap = w; }
void sideset(uint bits, bool opt, bool dirs);
void pins(int what, uint base, uint n);
void shift(int what, bool right, bool automatic, uint bits);
#define sm_config_set_sideset(c, b, o, d) sideset(b, o, d)
#define sm_config_set_out_pins(c, p, n) pins(0, p, n)
#define sm_config_set_set_pins(c, p, n) pins(1, p, n)
#define sm_config_set_in_pins(c, p) pins(2, p, 4)
#define sm_config_set_sideset_pins(c, p) pins(3, p, 2)
#define sm_config_set_out_shift(c, r, a, b) shift(0, r, a, b)
#define sm_config_set_in_shift(c, r, a, b) shift(1, r, a, b)
#define sm_config_set_clkdiv_int_frac(c, d, f) ((c)->divider = (d))
void pio_add_program_at_offset(PIO p, const pio_program_t *g, uint o);
#define pio_sm_claim(p, s)
void pio_sm_init(PIO p, uint sm, uint pc, const pio_sm_config *c);
void pio_sm_set_enabled(PIO p, uint sm, bool on);
#define pio_gpio_init(p, n)
#define gpio_set_slew_rate(n, s)
#define pio_sm_set_pins_with_mask(p, s, v, m)
#define pio_sm_set_consecutive_pindirs(p, s, b, n, o)
#define hw_set_bits(a, v)
void sleep_us(uint32_t us);
uint32_t time_us_32(void);
#define clk_sys 0
#define clock_get_hz(c) 150000000u
typedef int irqflags_t;
#define di() 0
#define irqrestore(i)
#define kprintf printf
#define kputs(s) fputs(s, stdout)
/* and of the kernel */
#include <errno.h>
#define BLKSIZE 512
typedef uintptr_t uaddr_t;
typedef uint_fast8_t (*transfer_function_t)(void);
typedef struct { uint8_t driver_data; transfer_function_t transfer; uint32_t drive_lba_count; } blkdev_t;
struct blkparam { uint8_t *addr; blkdev_t *blkdev; uint32_t lba; uint16_t nblock; bool is_read; };
extern struct blkparam blk_op;
struct fake_udata { int u_error; };
extern struct fake_udata udata;
blkdev_t *blkdev_alloc(void);
uint_fast8_t blkdev_minor(blkdev_t *b);
void put(uint32_t w);
uint32_t get(void);
#endif
