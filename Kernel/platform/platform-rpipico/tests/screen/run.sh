#!/bin/sh
# Test the LCD terminal with two screens on this computer.
cd "$(dirname "$0")" || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
# The one function that talks to the hardware
awk '/^void __not_in_flash_func\(spi_write_fast\)/ {
	print "void feed(const uint8_t *b, size_t n);"
	print "void spi_write_fast(spi_inst_t *spi, const uint8_t *src, size_t len) { feed(src, len); }"
	skip = 1; n++ }
	!skip { print }
	/^}/ { skip = 0 }
	END { exit n != 1 }' ../../lcdspi.c > "$W/lcd.c" || { echo "lcdspi.c has changed"; exit 2; }
cp ../../lcdspi.h ../../pico_ioctl.h "$W"
ln -s "$PWD/../../fonts" "$W/fonts"
bad=0
for option in "" -DCONFIG_SCROLLBACK; do
${CC:-cc} $option -w -g -O1 -DNUM_DEV_TTY_LCD=2 -fsanitize=address,undefined -DSRC='"'"$W/lcd.c"'"' -I"$W" -Istub -o "$W/screen" screen.c || exit 2
"$W/screen" || bad=1
done
exit $bad
