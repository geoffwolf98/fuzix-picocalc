#!/bin/sh
# Test awk and the number code of the library on this computer. "make" as an
# argument writes the expected results again: then check them by hand.
cd "$(dirname "$0")" || exit 2
A=$PWD/../../utils/awk; L=$PWD/../../../../../Library/libs
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
F="-m32 -msse2 -mfpmath=sse -funsigned-char -w -g -O1 -fsanitize=address,undefined"
export ASAN_OPTIONS=detect_leaks=0 TZ=UTC
sed 's/\bstrtod(/fz_strtod(/' "$L/strtod.c" > "$W/strtod.c"
${CC:-cc} $F -I"$A" -o "$W/awk" "$A/awk.c" "$A/compat.c" "$A/regex.c" -lm || exit 2
${CC:-cc} $F -I"$A" -o "$W/numbers" numbers.c "$W/strtod.c" "$L/fnum.c" "$A/compat.c" "$A/regex.c" -lm || exit 2
cp in "$W"; P=$PWD; cd "$W" || exit 2
while IFS= read -r p; do
	printf '%s\n' "--- $p"
	./awk "$p" in 2>&1
	echo "=$?"
done < "$P/progs.txt" > out
[ "$1" = make ] && cp out "$P/expected"
diff "$P/expected" out && echo "$(wc -l < "$P/progs.txt") programs ok" && ./numbers
