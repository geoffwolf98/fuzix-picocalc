#!/bin/sh
# The sounds, on the PC: beep.c with a pretend PWM. WAV=file.wav keeps what one would hear
cd "$(dirname "$0")" || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
mkdir "$W/pico" "$W/hardware"
for f in pico/stdlib.h hardware/pwm.h hardware/clocks.h hardware/irq.h kdata.h; do : > "$W/$f"; done
cp fake.h "$W/kernel.h"
cp ../../pico_ioctl.h ../../beep.h ../../beep.c "$W"
gcc -O1 -g -w -fsanitize=address,undefined -I"$W" sound.c -o "$W/t" -lm || exit 2
"$W/t" $WAV
