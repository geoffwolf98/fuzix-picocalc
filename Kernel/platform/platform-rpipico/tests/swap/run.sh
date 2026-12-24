#!/bin/sh
# Test how the kernel shares out memory and swaps, with processes that come, go,
# grow and shrink. Needs gcc -m32. SWAPPER=file tests another swapper.c.
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; K=$P/../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
sed "/PRIMASK\|cpsi/d; s/uint32_t ps;/uint32_t ps = 0;/" "$K/cpu-armm0/cpu.h" > "$W/cpu.h"
cp "${SWAPPER:-$P/swapper.c}" "$W/swapper_c.h"
${CC:-gcc} -m32 -funsigned-char -w -g -O1 -fno-builtin -fno-stack-protector -no-pie -fno-pic \
	-DTOTALMEM=${MEM:-360} -DPICO_RP2350=1 $DEFS -I"$W" -I"$P" -I"$K/include" -I"$K/cpu-armm0" -I"$K/platform" \
	-o "$W/swap" swap.c "$K/swap.c" || exit 2
bad=0
for mode in psram disk none; do
	for seed in 1 2 3 4 5 6 7 8; do
		"$W/swap" $mode $seed ${STEPS:-6000} > "$W/out" 2>&1 || { echo "FAIL $mode, seed $seed: $(tail -n 1 "$W/out")"; bad=1; }
	done
	echo "$mode: $(tail -n 1 "$W/out")"
done
exit $bad
