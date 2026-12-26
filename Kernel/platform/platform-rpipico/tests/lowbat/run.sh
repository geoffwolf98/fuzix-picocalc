#!/bin/sh
# When it beeps, says something and switches off
cd "$(dirname "$0")"; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
gcc -w -g -fsanitize=address,undefined -o "$W/t" lowbat.c && "$W/t"
