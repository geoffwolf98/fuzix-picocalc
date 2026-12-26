#!/bin/sh
# The linker, twice: as asked, and once more to a file that also says what each
# address in the program points to. For X or X.debug that is X.relocs. The Pico's
# flashprogs.py needs it, for programs that run from the flash.
arm-none-eabi-ld "$@" || exit
o= next=
for a; do
	[ "$next" ] && o=$a
	next=
	[ "$a" = -o ] && next=1
done
[ -z "$o" ] || exec arm-none-eabi-ld "$@" --emit-relocs -o "${o%.debug}.relocs"
