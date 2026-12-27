#!/bin/sh
# The drawing library, on the PC
cd "$(dirname "$0")" || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
gcc -O1 -g -w -fsanitize=address,undefined -DGRAPH_TEST -I../.. -I../../../../../Applications/graph graph.c -o "$W/t" || exit 2
"$W/t"
