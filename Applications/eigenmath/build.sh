# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/eigenmath
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
STACK=32768; export STACK
CF="$CPU -mword-relocations -fno-common -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-builtin -Werror=implicit-function-declaration -isystem $R/Library/include -DFUZIX -DSTACKROOM=$STACK"
arm-none-eabi-gcc $CF -Os -Wall -Wno-unused-variable -Wno-overflow -c port/fuzix.c -o "$O/fuzix.o" || exit 1
arm-none-eabi-gcc $CF -O2 -c ../graph/graph.c -o "$O/graph.o" || exit 1
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/eigenmath" --gc-sections \
	-L$R/Library/libs -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
arm-none-eabi-strip "$O/eigenmath"; arm-none-eabi-size "$O/eigenmath"
