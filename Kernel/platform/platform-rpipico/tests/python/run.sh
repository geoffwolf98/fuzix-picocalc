#!/bin/sh
# MicroPython, the program that goes in the image, on an emulated processor
# run.sh -n writes what is expected again, run.sh --flash has its code in the flash
cd "$(dirname "$0")" || exit 2
HERE=$PWD
W=$(mktemp -d "$PWD/../python-XXXXXX") || exit 2
trap 'rm -rf "$W"' EXIT
cp -r * "$W" && cd "$W" || exit 2
B=$HERE/../../utils/python
F=; [ "$1" = --flash ] && F=$1
run() { echo "--- $*"; python3 $HERE/../arm/run.py $F $T $B "$@"; }
{
	T=
	run words.py a b < /dev/null
	run -c 'import sys; print(sys.argv); sys.exit(3)' x -y < /dev/null
	run -m shape < /dev/null
	run none.py < /dev/null
	echo 'print("from a pipe", input())' | run
	echo typed | run -c 'print(input() * 2)'
	run -z < /dev/null
	T=--tty
	run < keys
} 2>&1 | tr -d '\r' | sed 's/\[\([0-9]*\), .*bytes of stack never used\]/[\1]/' > out
[ "$1" = -n ] && { cp out "$HERE/expected"; exit; }
diff expected out && echo "ok"
