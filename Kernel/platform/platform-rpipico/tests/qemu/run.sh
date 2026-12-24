#!/bin/sh
# Test the pre-emption code on an emulated Cortex-M33. Needs qemu-system-arm.
set -e
cd "$(dirname "$0")"
OUT=${OUT:-$(mktemp -d)}
P=../..
K=$P/../..
sed -n "/^void syscall_handler/,/^}/p" $P/main.c > "$OUT/syscall_handler.inc"
arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft ${OPT:--O2} -g -fno-strict-aliasing -mgeneral-regs-only -std=gnu11 -fno-builtin-printf \
	-DTOTALMEM=${TOTALMEM:-256} -DPICO_RP2350=1 -DTHIS_CORE=0 -I"$OUT" -I$P -I$K/include -I$K/cpu-armm0 -I$K/platform \
	$EXTRA -nostartfiles --specs=nosys.specs -T link.ld -w \
	test.c work.S $P/preempt.c $P/tricks.S $K/cpu-armm0/lowlevel-armm0.c syscall.c -o "$OUT/t.elf"
timeout ${LIMIT:-50} qemu-system-arm -M mps2-an505 -nographic -semihosting -icount shift=5 -kernel "$OUT/t.elf"
