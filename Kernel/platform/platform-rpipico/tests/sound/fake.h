#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#define TICKSPERSEC 200
#define __not_in_flash_func(x) x
#define __noinline __attribute__((noinline))
typedef struct { int x; } pwm_config;
struct slice { uint32_t cc; };
static struct { uint32_t intr; struct slice slice[12]; } PWM, *pwm_hw = &PWM;
static uint32_t clock_now = 150000000;
static int running, valid;
#define clk_sys 0
#define clock_get_hz(c) clock_now
#define PWM_DEFAULT_IRQ_NUM() 8
#define irq_set_exclusive_handler(n, f)
#define irq_set_enabled(n, on)
#define pwm_get_default_config() ((pwm_config){0})
#define pwm_config_set_wrap(c, n) (void)(c)
#define pwm_init(s, c, on)
#define pwm_set_both_levels(s, a, b) (PWM.slice[s].cc = (a) | (b) << 16)
#define gpio_set_function(p, f)
#define pwm_set_irq_enabled(s, on) (running = on)
typedef int irqflags_t;
#define di() 0
#define irqrestore(i)
typedef struct p_tab { uint8_t p_status; uint16_t p_pid; } *ptptr;
#define P_EMPTY 0
#define P_ZOMBIE 7
static struct p_tab ptab[3] = {{3, 1}, {1, 42}}, *ptab_end = ptab + 3;
static struct { int u_error; ptptr u_ptab; } udata = {0, ptab + 1};
#define valaddr_r(p, n) (n)
#define EINVAL 22
#define EFAULT 14
#define EAGAIN 11
