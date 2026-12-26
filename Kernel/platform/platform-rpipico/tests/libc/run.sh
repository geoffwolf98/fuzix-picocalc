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
arm-none-eabi-gcc $CPU -mword-relocations -Os -w -fno-builtin -fno-common -isystem $R/Library/include -c known.c -o "$W/known.o" &&
arm-none-eabi-ld $L/crt0_armm0.o "$W/known.o" -o "$W/known" -L$L -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static \
	-no-dynamic-linker -z max-page-size=4 -L"$(dirname "$(arm-none-eabi-gcc $CPU -print-libgcc-file-name)")" -lgcc \
	-T $R/Library/elfexe32.ld --no-export-dynamic || exit 2
python3 -c 'import sys; sys.stdout.buffer.write(bytes((i * 7 + i // 256) & 255 for i in range(40000)))' |
	python3 ../arm/run.py "$W/known" "$W/file" || bad=1
exit ${bad:-0}
