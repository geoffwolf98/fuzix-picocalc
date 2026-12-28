#!/bin/sh
# The arguments for a new program: the functions of syscall_execelf32.c with a small
# copy of what they need, up to the limit of 4096 characters and over it
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
sed -n '/^#define ARG_BUFS/,/^\/\* User.s execve/p' "$H/../../../../syscall_execelf32.c" | sed '$d' > "$W/args.h"
[ -s "$W/args.h" ] || exit 1
cc -m32 -w -g -fsanitize=address,undefined -fno-sanitize-recover -I "$W" -o "$W/t" "$H/args.c" && "$W/t"
