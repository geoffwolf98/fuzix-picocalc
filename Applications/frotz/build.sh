# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/frotz
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
CF="$CPU -mword-relocations -Os -g -ffunction-sections -fdata-sections -fwrapv -fno-strict-aliasing -fomit-frame-pointer -fno-builtin -w -isystem $R/Library/include -Isrc"
export O CF
ls src/*.c port/*.c | xargs -P 8 -I{} sh -c 'arm-none-eabi-gcc $CF -c {} -o "$O/$(basename {} .c).o"' || exit 1
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/frotz" --gc-sections -u frotz_more_stack \
	-L$R/Library/libs -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
# The stack grows down into it, so nothing may come after it
arm-none-eabi-nm -n "$O/frotz" | awk '/ frotz_more_stack$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$/ {print "after the stack: " $0; e = 1} END {exit e || !f}' || exit 1
arm-none-eabi-strip "$O/frotz"; arm-none-eabi-size "$O/frotz"
