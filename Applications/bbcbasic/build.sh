# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/bbcbasic
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
CF="$CPU -mword-relocations -std=gnu11 -fno-common -ffunction-sections -fdata-sections -fno-strict-aliasing -fomit-frame-pointer -fno-builtin -Werror=implicit-function-declaration -isystem $R/Library/include -Isrc -Iport -include port.h -DFUZIX -DPICO -DREDUCE_STACK_SIZE"
# The warnings go to a file, there are many. A function that is not declared is an error
c() { o=$1; f=$2; shift 2; arm-none-eabi-gcc $CF "$@" -c $f -o "$O/$o.o" 2> "$O/$o.txt" || { cat "$O/$o.txt"; touch "$O/failed"; }; }
rm -f "$O/failed"
# Without the inlining a FN takes a third less of the stack
FAST="-O2 -fno-inline-functions -fno-inline-small-functions -ffast-math -fno-finite-math-only -fno-signed-zeros"
c bbmain src/bbmain.c -Os -Wno-attributes & c bbexec src/bbexec.c $FAST & c bbeval src/bbeval.c $FAST &
c bbasmb src/bbasmb_arm_v6m.c -Os & c bbdata src/bbdata_arm_32.s & c bbccos src/bbccos.c -Os &
c port port/port.c -Os & c bbcfuzix port/bbcfuzix.c -Os & c bbcgraph port/bbcgraph.c -Os & c bbcvi port/bbcvi.c -Os $VITEST &
c graph ../graph/graph.c -O2 & c format ../lua/port/format.c -Os & wait
[ -e "$O/failed" ] && exit 1
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/bbcbasic" --gc-sections -u bbc_more_stack \
	-L$R/Library/libs -lmarmm0 -lcarmm0 -lmarmm0 -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
# The stack grows down into it, so nothing may come after it
arm-none-eabi-nm -n "$O/bbcbasic" | awk '/ bbc_more_stack$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$/ {print "after the stack: " $0; e = 1} END {exit e || !f}' || exit 1
cp "$O/bbcbasic" "$O/bbcbasic.sym"; arm-none-eabi-strip "$O/bbcbasic"; arm-none-eabi-size "$O/bbcbasic"
