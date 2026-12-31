# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/teletext
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
STACK=8192; export STACK
CF="$CPU -Os -mword-relocations -fno-common -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-builtin -Wall -Werror=implicit-function-declaration -isystem $R/Library/include $DEFS"
arm-none-eabi-gcc $CF -c teletext.c -o "$O/main.o" || exit 1
arm-none-eabi-gcc $CF -c ../graph/graph.c -o "$O/graph.o" || exit 1
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O/main.o" "$O/graph.o" -o "$O/teletext" --gc-sections \
	-L$R/Library/libs -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
arm-none-eabi-strip "$O/teletext"; arm-none-eabi-size "$O/teletext"
