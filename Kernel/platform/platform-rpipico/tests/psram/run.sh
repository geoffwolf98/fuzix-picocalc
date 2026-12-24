#!/bin/sh
# Run the PSRAM driver and its PIO program, one clock at a time, against a
# pretend chip. Needs psram.pio.h from a build of the kernel.
cd "$(dirname "$0")" || exit 2
P=$PWD/../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
mkdir "$W/pico" "$W/hardware"
for f in pico/stdlib.h hardware/clocks.h kernel.h printf.h picosdk.h kdata.h blkdev.h; do : > "$W/$f"; done
echo '#include "fakesdk.h"' > "$W/hardware/pio.h"
cp "$P/build/psram.pio.h" fakesdk.h "$P/psram.c" "$P/psram.h" "$P/ramdisk.c" "$P/ramdisk.h" "$W" || exit 2
grep -q "PSRAM_TEST" "$P/psram.c" || exit 2
[ "$P/build/psram.pio.h" -nt "$P/psram.pio" ] || { echo "build the kernel first"; exit 2; }
${CC:-cc} -w -g -O2 -fsanitize=address,undefined -DPSRAM_TEST -I"$W" -o "$W/t" chip.c || exit 2
"$W/t"
