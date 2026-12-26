#!/bin/sh
# Test the pseudo terminals on this computer: devpty.c with the kernel's own tty.c
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; K=$P/../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
sed "/PRIMASK\|cpsi/d; s/uint32_t ps;/uint32_t ps = 0;/" "$K/cpu-armm0/cpu.h" > "$W/cpu.h"
{ echo '#include <kernel.h>'; echo '#include <kdata.h>'; echo '#include <tty.h>'; echo '#ifndef TTY_INIT_BAUD'; echo '#define TTY_INIT_BAUD B9600'; echo '#endif'
sed -n '/^bool insq/,/^}/p;/^bool remq/,/^}/p;/^void clrq/,/^}/p;/^bool uninsq/,/^}/p' "$K/devio.c"
sed -n '/^const struct termios ttydflt/,/^};/p' "$K/start.c"; } > "$W/queue.c"
${CC:-gcc} -m32 -funsigned-char -g -O1 -w -fno-builtin -fno-stack-protector -no-pie -fno-pic -fsanitize=address,undefined -fno-sanitize=alignment \
	-DTOTALMEM=340 -DPICO_RP2350=1 -DCONFIG_WIFI -I"$W" -I"$P" -I"$K/include" -I"$K/cpu-armm0" -I"$K/platform" \
	-o "$W/pty" pty.c "$P/devpty.c" "$K/tty.c" "$W/queue.c" "$K/usermem.c" || exit 2
for seed in 1 2 3 4 5 6 7 8; do timeout 50 "$W/pty" $seed > "$W/o$seed" 2>&1 || { echo "seed $seed"; tail -n 15 "$W/o$seed"; exit 1; }; done
tail -n 1 "$W/o1"
