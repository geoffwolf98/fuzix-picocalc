#!/bin/sh
# Test the SD card driver against a pretend card with errors on the wires.
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; D=$P/../../dev
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
mkdir "$W/hardware" "$W/dev"
cat > "$W/hardware/spi.h" <<'END'
#ifndef FAKE_SPI
#define FAKE_SPI
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
typedef int spi_inst_t;
#define spi0 ((spi_inst_t *)0)
#define gpio_init(p)
#define gpio_set_function(p, f)
#define gpio_set_dir(p, d)
#define spi_init(s, b) spi_set_baudrate(s, b)
#define spi_set_format(a, b, c, d, e)
void gpio_put(int pin, bool high);
int spi_write_blocking(spi_inst_t *s, const uint8_t *p, size_t n);
int spi_read_blocking(spi_inst_t *s, uint8_t c, uint8_t *p, size_t n);
unsigned spi_set_baudrate(spi_inst_t *s, unsigned b);
#endif
END
cat > "$W/timer.h" <<'END'
#include <sys/types.h>
typedef uint16_t ticks_type;
#define timer_t ticks_type
timer_t set_timer_duration(uint16_t d);
uint8_t timer_expired(timer_t t);
#define set_timer_ms(x) set_timer_duration(x)
#define set_timer_sec(x) set_timer_duration(x)
END
echo "bool esuper(void);" > "$W/globals.h"
for f in picosdk.h lcdspi.h config.h; do : > "$W/$f"; done
cp "$D/devsd.h" "$W/dev"; cp "$P/devsdspi.c" "$W"
build() {
	${CC:-cc} -w -g -O1 -fsanitize=address,undefined -UCONFIG_SD_FATIMG -Dbarrier\(\)= -DCONFIG_SD -DCONFIG_PICOCALC -DSD_DRIVE_COUNT=1 "$@" \
		-include stdint.h -I"$W" -I../stub -I"$D" -I"$P" card.c "$W/devsdspi.c" "$D/devsd.c" "$D/devsd_discard.c"
}
build -DCONFIG_SD_CRC -o "$W/card" || exit 2
bad=0
# Four seeds side by side
one() {	# name, limit, rate, slowest and fastest speed allowed at the end
	for seed in 1 2 3 4; do
		{ "$W/card" $seed $2 $3 > "$W/out$seed" 2>&1; echo $? > "$W/r$seed"; } &
	done
	wait
	for seed in 1 2 3 4; do
		mv "$W/out$seed" "$W/out"; r=$(cat "$W/r$seed")
		s=$(sed -n 's/.*ended at \([0-9]*\) MHz/\1/p' "$W/out")
		if [ $r != 0 ] || [ "${s:-0}" -lt $4 ] || [ "$s" -gt $5 ]; then
			echo "FAIL $1, seed $seed:"; tail -n 6 "$W/out"; bad=1
		fi
	done
	echo "$1: $(tail -n 1 "$W/out")"
}
one "no errors" 0 0 25 25
one "a few errors" 0 2000000 18 25
one "errors over 12 MHz" 12 3000 12 12
one "many errors over 4 MHz" 4 300 4 4
# The same without the checks has to go wrong, or this tests nothing
build -DCONFIG_SD_CRC_OFF -o "$W/old" 2> "$W/err" && "$W/old" 2 12 20000 > "$W/out" 2>&1
grep -q " [1-9][0-9]* WRONG" "$W/out" || { echo "FAIL: no damage without the checks"; cat "$W/err" "$W/out" | tail; bad=1; }
echo "without the checks: $(tail -n 1 "$W/out")"
exit $bad
