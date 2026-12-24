#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef unsigned uint; typedef int irqflags_t; typedef int ttyready_t;
#define TTY_READY_NOW 1
#define CONFIG_PICOCALC
#define __not_in_flash_func(x) x
typedef struct {uint32_t dr,sr,icr;} spi_hw_t; typedef struct {int n;} spi_inst_t;
extern spi_inst_t S1; 
#define spi1 (&S1)
extern spi_hw_t H; void feed(const uint8_t*,size_t);
extern int dc,cs; extern int irqoff;
static inline irqflags_t di(void){int o=irqoff;irqoff=1;return o;}
static inline void irqrestore(irqflags_t f){irqoff=f;}
#define panic(x) (puts(x),abort())
#define tight_loop_contents()
#define busy_wait_at_least_cycles(n)
#define spi_is_writable(s) 1
#define spi_is_readable(s) 0
#define spi_get_hw(s) (&H)
#define SPI_SSPSR_BSY_BITS 0
#define SPI_SSPICR_RORIC_BITS 0
#define gpio_put(p,v) do{if((p)==14)dc=(v);if((p)==13)cs=(v);}while(0)
#define spi_write_blocking(s,b,n) feed((const uint8_t*)(b),n)
#define spi_write_read_blocking(a,b,c,d)
#define spi_read_blocking(a,b,c,d)
#define spi_set_baudrate(a,b)
#define spi_init(a,b)
#define gpio_init(a)
#define gpio_set_dir(a,b)
#define gpio_set_function(a,b)
#define gpio_set_pulls(a,b,c)
#define gpio_pull_up(a)
#define gpio_pull_down(a)
#define gpio_xor_mask(a)
#define gpio_set_drive_strength(a,b)
#define gpio_set_input_hysteresis_enabled(a,b)
#define sleep_us(x)
#define sleep_ms(x)
#define TICKSPERSEC 200
