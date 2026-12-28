#!/bin/bash
# The commands from BusyBox on this computer, compared with what the original printed
# (expected). run.sh -n BUSYBOX writes that again, with an original 1.36.1 built with
# make defconfig, without UNICODE_SUPPORT and with FEATURE_GZIP_LEVELS
H=$(cd "$(dirname "$0")" && pwd); U=$H/../../utils/busybox; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
export ASAN_OPTIONS=detect_leaks=0 LC_ALL=C TZ=UTC
if [ "$1" = -n ]; then B=$2; else
	B=$W/busybox; cc -w -Werror=implicit-function-declaration -g -fsanitize=address,undefined -DON_PC -D_GNU_SOURCE -I "$U" -o "$B" "$U"/*.c || exit 1
fi
mkdir "$W/d" && cd "$W/d" || exit 1
printf 'one\ttwo\nthree four five six seven eight nine ten eleven twelve\n\n\tindented        by tabs\nlast without end' > a
printf 'A\nB\nC\n' > b; printf '1\n2\n3\n4\n5\n' > c; : > empty
printf 'x\001\002hello world\000ab\000abcd\377\tTab start\nend12345' > bin; printf 'aaaaaaaaaaaaaaaaaaaaaaaaa\b\b\bbb\rcc\n' > back
mkdir dir; ln -s a la; ln -s ../d/dir ld; ln -s ld/../a l2; ln -s loop loop; ln -s none broken; ln -s "$W/d/dir" labs
export BB=$B; umask 022
cp a old; sed -e 's/two/TWO/' -e 's/^last.*/the end/' a > new; seq 60 > n1; sed -e 5d -e 's/^30$/thirty/' -e '50a more' n1 > n2
diff -u old new | sed 's/\t20.*//' > d1; diff -u n1 n2 | sed 's/\t20.*//' > d2; seq 3 | diff -u /dev/null - | sed '1,2d;1i --- /dev/null\n+++ sub/made' > d3
for i in $(seq 400); do echo "line $i of some text that comes again and again, $((i * i % 97))"; done > text; head -c 100000 /dev/zero > zero
seq 1 20000 | sed 's/7/seven/g' | tr -d '\n' > longer; touch -d '2024-05-06 07:08:09' a; mkdir -p t/x/y t/z; touch t/1 t/x/2 t/x/y/3; ln -s 1 t/link
n=0
while IFS= read -r line; do
	case $line in ''|'#'*) continue;; esac
	n=$((n + 1)); echo "--- $line"
	( b() { "$B" "$@"; }; eval "$line" ) 2> "$W/err" < c; e=$?
	# What it says when something is wrong is in our words, so only that it says something
	[ -s "$W/err" ] && echo "(complains)"; echo "= $e"
	grep "runtime error\|AddressSanitizer" "$W/err"
done < "$H/commands" | LC_ALL=C sed "s#$W#W#g" > "$W/out"
[ "$1" = -n ] && { cp "$W/out" "$H/expected"; grep -ac "^---" "$H/expected"; exit; }
diff -a "$H/expected" "$W/out" && echo "$(grep -ac "^---" "$W/out") commands as the original"
