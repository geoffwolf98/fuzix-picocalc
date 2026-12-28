#!/bin/sh
# The FUZIX library against known answers. dirname() once looped for ever, and
# sshd with it after it had made a new host key.
cd "$(dirname "$0")" || exit 2
R=../../../../..
L=$R/Library/libs
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
# Not the libgen.h of this computer, it has other names for them
cp $R/Library/include/libgen.h "$W" || exit 2
${CC:-cc} -Wall -fsanitize=address,undefined -Dbasename=fz_basename -Ddirname=fz_dirname -I "$W" \
	-o "$W/t" names.c "${DIRNAME:-$L/dirname.c}" $L/basename.c || exit 2
timeout 10 "$W/t" || bad=1

# The library as programs get it, on the emulated processor
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
arm() {
	arm-none-eabi-gcc $CPU -mword-relocations -Os -w -fno-builtin -fno-common -isystem $R/Library/include -c $1.c -o "$W/$1.o" &&
	arm-none-eabi-ld $L/crt0_armm0.o "$W/$1.o" $2 -o "$W/$1" -L$L -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static \
		-no-dynamic-linker -z max-page-size=4 -L"$(dirname "$(arm-none-eabi-gcc $CPU -print-libgcc-file-name)")" -lgcc \
		-T $R/Library/elfexe32.ld --no-export-dynamic
}
arm known && arm zone && arm same $L/vfprintf_m.o && ${CC:-cc} -w -D_GNU_SOURCE -o "$W/pc" same.c || exit 2
python3 -c 'import sys; sys.stdout.buffer.write(bytes((i * 7 + i // 256) & 255 for i in range(40000)))' |
	python3 ../arm/run.py "$W/known" "$W/file" || bad=1
${CC:-cc} -w -D_GNU_SOURCE -DON_PC -o "$W/zonepc" zone.c || exit 2
for z in 0 1 2 3 4; do
	python3 ../arm/run.py "$W/zone" $z </dev/null | tr -d '\r' > "$W/z"; tail -n 1 "$W/z"
	"$W/zonepc" $z | cmp - "$W/z" || { "$W/zonepc" $z | diff - "$W/z" | head -8; bad=1; }
done
arm numbers $L/vfprintf_m.o && ${CC:-cc} -w -DON_PC -D_GNU_SOURCE -o "$W/numberspc" numbers.c -lm && mv "$W/pc" "$W/samepc" || exit 2
for t in same numbers; do
	python3 ../arm/run.py "$W/$t" </dev/null | tr -d '\r' > "$W/arm.txt"; "$W/${t}pc" > "$W/pc.txt"
	if cmp "$W/arm.txt" "$W/pc.txt"; then echo "$t: $(wc -l < "$W/pc.txt") lines like this computer's"; else diff "$W/arm.txt" "$W/pc.txt" | head -40; bad=1; fi
done
arm pipe && printf '1\n2\n3\n4\n5\n' | python3 ../arm/run.py "$W/pipe" || bad=1
exit ${bad:-0}
