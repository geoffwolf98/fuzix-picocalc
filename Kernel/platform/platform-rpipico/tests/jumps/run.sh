#!/bin/sh
# run.sh [KERNEL.elf]: this processor has only Thumb code. A function in assembly that
# is not marked with .thumb_func gets a jump to ARM code as soon as it is far away,
# in the flash or in the RAM, and that is a crash.
E=${1:-$(dirname "$0")/../../build-wifi/fuzix.elf}
[ -s "$E" ] || { echo "no kernel: $E"; exit 1; }
T=$(mktemp); trap 'rm -f "$T"' EXIT
arm-none-eabi-objdump -d "$E" > "$T" || exit 1
n=$(grep -c 'bl\b' "$T")
[ "$n" -gt 1000 ] || { echo "that is not a kernel"; exit 1; }
if grep -P '\tblx\t[0-9a-f]+ <|\te51ff004 ' "$T"; then
	echo "jumps to ARM code"; exit 1
fi
echo "$n calls, none to ARM code"
