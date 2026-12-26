#!/bin/sh
# dirname() and basename() of the FUZIX library, against known answers. dirname()
# once looped for ever, and sshd with it after it had made a new host key.
cd "$(dirname "$0")" || exit 2
L=../../../../../Library/libs
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
# Not the libgen.h of this computer, it has other names for them
cp ../../../../../Library/include/libgen.h "$W" || exit 2
${CC:-cc} -Wall -fsanitize=address,undefined -Dbasename=fz_basename -Ddirname=fz_dirname -I "$W" \
	-o "$W/t" names.c "${DIRNAME:-$L/dirname.c}" $L/basename.c || exit 2
timeout 10 "$W/t"
