#!/bin/sh
# Losing the network and joining again
cd "$(dirname "$0")"; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
gcc -w -g -fsanitize=address,undefined -Istub -I../.. -o "$W/t" wifi.c -x c ../../wifi.c ../../wifilog.c && "$W/t"
