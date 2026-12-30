# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/play
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
CF="$CPU -mword-relocations -O2 -fno-common -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-builtin -Werror=implicit-function-declaration -isystem $R/Library/include -Imad -DNDEBUG -DFPM_64BIT -DSIZEOF_INT=4 -DSIZEOF_LONG=4 -DSIZEOF_LONG_LONG=8 -DHAVE_LIMITS_H -DHAVE_ASSERT_H"
for i in bit fixed frame huffman layer12 layer3 stream synth timer; do
	arm-none-eabi-gcc $CF -w -c mad/$i.c -o "$O/$i.o" || exit 1
done
arm-none-eabi-gcc $CF -Wall -c play.c -o "$O/play.o" || exit 1
# The largest step of an MP3 has 7 KB on the stack
STACK=12288 sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/play" --gc-sections \
	-L$R/Library/libs -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
arm-none-eabi-strip "$O/play"; arm-none-eabi-size "$O/play"
