#!/bin/sh
# Test the memory protection and the pre-emption on an emulated Cortex-M33. Needs
# qemu-system-arm.
set -e
cd "$(dirname "$0")"
OUT=${OUT:-$(mktemp -d)}
P=../..
K=$P/../..
arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft ${OPT:--O2} -g -fno-strict-aliasing -mgeneral-regs-only -std=gnu11 -fno-builtin-printf \
	-DTOTALMEM=${TOTALMEM:-256} -DPICO_RP2350=1 -DTHIS_CORE=0 -I"$OUT" -I$P -I$K/include -I$K/cpu-armm0 -I$K/platform \
	$EXTRA -nostartfiles --specs=nosys.specs -T link.ld -w \
	test.c work.S $P/preempt.c $P/protect.c $P/protect.S $P/tricks.S $K/cpu-armm0/lowlevel-armm0.c -o "$OUT/t.elf"
timeout ${LIMIT:-50} qemu-system-arm -M mps2-an505 -nographic -semihosting-config enable=on -icount shift=5 -kernel "$OUT/t.elf"
