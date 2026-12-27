# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/wget
# build.sh -pc PROGRAM [options for gcc]: the same for this computer, for the tests
cd "$(dirname "$0")" || exit 1
B="-Ibearssl/inc -Ibearssl/src -DBR_USE_GETENTROPY=0 -DBR_USE_URANDOM=0 -DBR_USE_UNIX_TIME=0 -DBR_RDRAND=0 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_64=0 -DBR_LOMUL=0"
if [ "$1" = -pc ]; then
	N=$2; shift 2; O=$(mktemp -d) || exit 1
	export B; find bearssl/src -name '*.c' | xargs -P 10 -n 12 sh -c 'for f in "$@"; do gcc -w -g -O1 -funsigned-char $B -c $f -o "$0/$(basename $f .c).o" || exit 255; done' "$O" || exit 1
	ar rc "$O/b.a" "$O"/*.o; gcc -w -g -DON_PC -funsigned-char $B "$@" -o "$N" fetch.c tls.c "$O/b.a"; R=$?
	rm -rf "$O"; exit $R
fi
R=$(cd ../.. && pwd); O=$1; mkdir -p "$O" || exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
export O CF="$CPU -mword-relocations -Os -g -ffunction-sections -fdata-sections -fno-strict-aliasing -fomit-frame-pointer -fno-builtin -w -isystem $R/Library/include $B $EXTRA"
( ls *.c ../netd/gethostbyname.c; find bearssl/src -name '*.c' ) | xargs -P 10 -I{} sh -c 'arm-none-eabi-gcc $CF -c {} -o $O/$(basename {} .c).o 2>> $O/err.$$'
cat "$O"/err.* 2>/dev/null | grep -A3 "error" && exit 1
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o "$O"/*.o -o "$O/wget" \
	--gc-sections -u web_more_stack -L$R/Library/libs -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
# The stack grows down into it, so nothing may come after it
arm-none-eabi-nm -n "$O/wget" | awk '/ web_more_stack$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$/ {print "after the stack: " $0; e = 1} END {exit e || !f}' || exit 1
arm-none-eabi-strip "$O/wget"; ls -l "$O/wget"
