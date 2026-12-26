#!/bin/sh
# Who gets in: the accounts of Applications/ssh/port/server.c, with the library's
# crypt() and Dropbear's rule that an empty stored password lets nobody in
cd "$(dirname "$0")" || exit 2
R=../../../../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
sed -n '/^struct passwd \*fuzix_account/,/^}/p' $R/Applications/ssh/port/server.c > "$W/accounts.c"
sed -n '/^char \*crypt/,/^}/p' $R/Library/libs/crypt.c | sed 's/unsigned long/unsigned int/g; s/sizeof(long)/4/; s/\*crypt(/*fcrypt(/' > "$W/crypt.c"
${CC:-gcc} -g -funsigned-char -fno-strict-aliasing -Wno-parentheses -I"$W" -o "$W/login" login.c && "$W/login"
