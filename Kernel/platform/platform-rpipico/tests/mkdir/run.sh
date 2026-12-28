#!/bin/sh
# mkdir, above all -p: with /a/b it called itself until the stack was used up
H=$(cd "$(dirname "$0")" && pwd); R=$H/../../../../..
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; bad=0
cc -w -o "$W/mkdir" "$R/Applications/util/mkdir.c" || exit 1
m() { "$W/mkdir" "$@" > "$W/out" 2>&1; }
is() { [ -d "$W/d/$1" ] || { bad=1; echo "FAIL: no $1"; }; }
no() { if m "$@"; then bad=1; echo "FAIL: should fail: $*"; fi; }
yes() { m "$@" || { bad=1; echo "FAIL: $*"; cat "$W/out"; }; }
mkdir "$W/d"; cd "$W/d" || exit 1
yes -p "$W/d/a/b/c"; is a/b/c
yes -p "$W/d/a/b/c"
yes -p "$W/d//e///f//"; is e/f
yes -p g/h; is g/h
yes -p /
yes i j; is i; is j
yes k/; is k
echo x > file
no i; no l/m; no -p file; no -p file/x; no; no -p; no -x n
# The real one: the emulator can not make directories, but it sees the stack
python3 "$H/../arm/run.py" "$R/Applications/util/mkdir" -p /a/b/c </dev/null > "$W/out" 2>&1
grep -q "^.1, 3[0-9]* of" "$W/out" || { bad=1; echo "FAIL: the real one"; cat "$W/out"; }
[ $(find . | wc -l) = 12 ] || { bad=1; echo "FAIL: something else was made"; find .; }
[ $bad = 0 ] && echo "mkdir: all ok"; exit $bad
