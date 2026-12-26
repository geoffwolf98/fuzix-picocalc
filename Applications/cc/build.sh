#!/bin/sh
# build.sh FOLDER: compiles into FOLDER, a new one. There it makes the programs
# cc, cpp, cc0, cc1, cc2 and ld, and in FOLDER/sys what goes in /usr/include and
# /usr/lib. FOLDER/files are the lines for ucp, to put it all in an image.
mkdir -p "$1" || exit 1
O=$(cd "$1" && pwd)
cd "$(dirname "$0")" || exit 1
make -r -j8 BUILD="$O" "ARMM0_CPU=-mcpu=cortex-m33 -mfloat-abi=soft -mword-relocations" > "$O/log" 2>&1 || { tail -20 "$O/log"; exit 1; }
python3 pack.py "$O"
