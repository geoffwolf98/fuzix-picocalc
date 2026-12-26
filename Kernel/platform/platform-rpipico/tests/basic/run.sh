#!/bin/sh
# BBC BASIC, the program that goes in the image, on an emulated processor
cd "$(dirname "$0")" || exit 2
B=../../utils/bbcbasic
trap 'rm -f data.txt out' EXIT
{
	for i in files words errors code; do
		echo "--- $i"
		python3 ../arm/run.py $B -quit $i.bas < /dev/null
	done
	for i in keys1 keys2 keys3; do
		echo "--- $i"
		python3 ../arm/run.py --tty $B < $i | python3 -I screen.py | sed "s/^.aaa*\$/|aaa.../" | uniq
	done
} 2>&1 | tr -d '\r' | sed '/bytes of stack never used/s/,.*//' > out
[ "$1" = -n ] && { cp out expected; exit; }
diff expected out && echo "ok"
