#!/bin/sh
# Test the keyboard link against a pretend keyboard chip, with some transfers
# failing: no key may get lost or changed by asking for the battery.
cd "$(dirname "$0")" || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
mkdir "$W/pico" "$W/hardware"
cat > "$W/pico/stdlib.h" <<'END'
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef int i2c_inst_t;
#define i2c1 ((i2c_inst_t *)0)
#define gpio_set_function(p, f)
#define gpio_pull_up(p)
#define gpio_init(p)
#define gpio_set_dir(p, d)
#define gpio_get(p) 1
#define busy_wait_us(n)
#define i2c_init(m, s)
#define i2c_deinit(m)
#define PICO_ERROR_GENERIC -1
#define PICO_ERROR_TIMEOUT -2
uint32_t time_us_32(void);
#define time_us_64() 0ull
int i2c_write_timeout_us(i2c_inst_t *m, uint8_t a, const uint8_t *p, size_t n, bool s, unsigned t);
int i2c_read_timeout_us(i2c_inst_t *m, uint8_t a, uint8_t *p, size_t n, bool s, unsigned t);
END
for f in pico/stdio.h pico/platform.h hardware/gpio.h hardware/i2c.h; do : > "$W/$f"; done
echo "void klog_putc(char c); void log_when(uint32_t s);" > "$W/klog.h"
cp ../../i2ckbd.c ../../i2ckbd.h ../../sysrq.c ../../sysrq.h "$W"
${CC:-cc} -w -g -O1 -fsanitize=address,undefined -I"$W" kbd.c "$W/i2ckbd.c" -o "$W/kbd" || exit 2
"$W/kbd" || exit 1
${CC:-cc} -w -g -O1 -DKEY_TEST -fsanitize=address,undefined -I"$W" sysrq.c -o "$W/sysrq" || exit 2
"$W/sysrq"
