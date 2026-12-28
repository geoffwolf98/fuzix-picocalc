#!/bin/sh
# The linker, twice: as asked, and once more to a file that also says what each
# address in the program points to. For X or X.debug that is X.relocs. The Pico's
# flashprogs.py needs it, for programs that run from the flash.
# STACK=bytes in the environment: how much stack the program needs, if not 4096.
arm-none-eabi-ld "$@" || exit
o= next=
for a; do
	[ "$next" ] && o=$a
	next=
	[ "$a" = -o ] && next=1
done
[ -z "$o" ] && exit
r=${o%.debug}.relocs
arm-none-eabi-ld "$@" --emit-relocs -o "$r" || exit
[ -z "$STACK" ] || exec python3 "$(dirname "$0")/elf-stack.py" "$STACK" "$o" "$r"
