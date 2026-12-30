#!/bin/sh
# BBC BASIC, the program that goes in the image, on an emulated processor
# run.sh -n writes what is expected again, run.sh --flash has its code in the flash
cd "$(dirname "$0")" || exit 2
HERE=$PWD
W=$(mktemp -d "$PWD/../basic-XXXXXX") || exit 2	# as deep, for the paths in them
trap 'rm -rf "$W"' EXIT
cp * "$W" && cd "$W" || exit 2
B=$HERE/../../utils/bbcbasic
F=; [ "$1" = --flash ] && F=$1
{
	for i in files words errors code sums list; do
		echo "--- $i"
		python3 $HERE/../arm/run.py $F $B -quit $i.bas < /dev/null
	done
	echo "--- loop"	# what goes out while a key is looked for must not get lost
	python3 $HERE/../arm/run.py --big $F --tty $B -quit loop.bas < /dev/null | tail -n 2
	for i in 1 2 3 4 5; do
		echo "--- picture $i"	# with KEEP=folder they are there to look at
		printf '\0 \0 ' | python3 $HERE/../arm/run.py --big --flash --tty $B -quit pic$i.bas
		echo; cksum screen.ppm; [ -z "$KEEP" ] || mv screen.ppm "$KEEP/pic$i.ppm"
	done
	echo "--- keys of the PicoCalc"
	RUN_TERM=vt52 python3 $HERE/../arm/run.py $F --tty $B < keys4 | python3 -I screen.py | uniq
	echo "--- sound"
	python3 $HERE/../arm/run.py --big $F --tty $B -quit sound.bas < /dev/null
	echo
	echo "--- over ssh"	# the picture is on the PicoCalc, and the text in both
	RUN_SSH=1 python3 $HERE/../arm/run.py --big --flash --tty $B < keys5 | python3 -I screen.py | uniq
	cksum screen.ppm; [ -z "$KEEP" ] || mv screen.ppm "$KEEP/ssh.ppm"
	echo "--- modes"	# in and out of graphics: only what is typed for text may be seen here
	python3 $HERE/../arm/run.py --big --flash --tty $B < modes | grep -a "^text\|^picture\|^last"
	cksum screen.ppm
	for i in keys1 keys2 keys3; do
		echo "--- $i"
		python3 $HERE/../arm/run.py $F --tty $B < $i | python3 -I screen.py | sed "s/^.aaa*\$/|aaa.../" | uniq
	done
} 2>&1 | tr -d '\r' | sed '/bytes of stack never used/s/,.*//' > out
[ "$1" = -n ] && { cp out "$HERE/expected"; exit; }
diff expected out && echo "ok"
