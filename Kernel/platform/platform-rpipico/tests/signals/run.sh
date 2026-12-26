#!/bin/sh
# What each signal does to a program
cd "$(dirname "$0")" || exit 2; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
K=../../../..
grep "^#define[[:space:]]*SIG[A-Z0-9]*[[:space:]]*[0-9]" $K/include/kernel.h | grep -v SIGQUIT > "$W/signals.inc"
sed -n '/^#define SIGBIT/,/^void ssig/p' ${PROCESS:-$K/process.c} | sed '$d; /^#undef/d' > "$W/chksig.inc"
gcc -w -g -fsanitize=address,undefined -I"$W" -o "$W/t" signals.c && "$W/t"
