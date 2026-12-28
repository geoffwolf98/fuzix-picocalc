# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/lua
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
CF="$CPU -mword-relocations -Os -g -ffunction-sections -fdata-sections -fno-strict-aliasing -fomit-frame-pointer -fno-builtin -w -isystem $R/Library/include -Iport -include port.h"
export O CF
ls src/*.c port/*.c | xargs -P 8 -I{} sh -c 'arm-none-eabi-gcc $CF -c {} -o "$O/$(basename {} .c).o"' || exit 1
STACK=24576 sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/lua" --gc-sections \
	-L$R/Library/libs -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
arm-none-eabi-strip "$O/lua"; arm-none-eabi-size "$O/lua"
