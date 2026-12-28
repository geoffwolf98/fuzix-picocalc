#!/bin/sh
# Run selftest on this computer, with the FUZIX commands built from the sources
# that the image uses. Needs a cc that can do -m32. The library and kernel are
# then those of this computer: run selftest on the PicoCalc to test the others.
#
# Usage: tests/commands.sh [-v] [-n times] [group...]
cd "$(dirname "$0")/.." || exit 2
P=$PWD; R=$P/../../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
mkdir "$W/bin" "$W/src" "$W/inc"
cp "$R/Library/include/regexp.h" "$W/inc"
cat > "$W/src/extra.c" <<E
#include <stdio.h>
char *_ultoa(unsigned long v) { static char b[24]; sprintf(b, "%lu", v); return b; }
char *_ltoa(long v) { static char b[24]; sprintf(b, "%ld", v); return b; }
E
# char is unsigned on ARM
FLAGS="-m32 -funsigned-char -w -std=gnu89 -fcommon -D_GNU_SOURCE -I$W/inc -include stdint.h
 -include stdarg.h -DS_ISDEV(m)=(S_ISCHR(m)||S_ISBLK(m)) -include string.h -include errno.h -include getopt.h -include sys/stat.h"
missing=
${CC:-cc} -m32 -funsigned-char -w -I utils/awk -o "$W/bin/awk" utils/awk/*.c -lm || missing=" awk"
for p in tr cut uniq sort sed grep fgrep head tail cat wc cksum rev join comm \
	look tsort cmp diff split od dd ed m4 make dc expr seq factor basename \
	dirname env cal tee xargs mkdir cp ls find tar rm rmdir \
	touch chmod echo sleep time; do
	c=$(sed -n "s|^#*bget ../../../\(Applications/.*/$p\)\$|\1|p" update-flash.sh | tail -1)
	s=$R/$c.c
	x=$W/src/extra.c
	[ $p = grep ] && x="$x $R/Library/libs/regexp.c"
	# Some names now belong to the C library
	if [ -n "$c" ] && [ -f "$s" ] &&
		sed 's/\bgetline\b/fz_getline/g; s/\bbasename\b/fz_basename/g
			s/\bgetwd\b/fz_getwd/g; s/\bdiv(/fz_div(/g; s/^NULL, stdout}};/NULL, NULL}};/
			s/^FILE \*offp = stdout;/FILE *offp; __attribute__((constructor)) static void io(void) { offp = outfile[0].fp = stdout; }/
			s/tms_etime/tms_cutime/g	# only FUZIX has that one
			s/gets_s(\([a-z]*\), *[^)]*)/fgets(\1,sizeof \1,stdin)/' "$s" > "$W/src/$p.c" &&
		${CC:-cc} $FLAGS -iquote "$(dirname "$s")" -o "$W/bin/$p" "$W/src/$p.c" $x -lm 2>"$W/src/$p.log"
	then :; else
		missing="$missing $p"
		rm -f "$W/bin/$p"
	fi
done
${CC:-cc} -m32 -w -O1 -g -fsanitize=address,undefined -funsigned-char -o "$W/bin/md5sum" utils/md5sum.c && ln "$W/bin/md5sum" "$W/bin/sha256sum" || missing="$missing md5sum"
ln "$W/bin/cp" "$W/bin/mv" && ln "$W/bin/cp" "$W/bin/ln"
[ -n "$missing" ] && echo "not built here, so this computer's own are used:$missing"
[ -n "$KEEP" ] && cp -r "$W" "$KEEP"
${CC:-cc} -w -O1 -g -fsanitize=address,undefined -DON_PC -DDIR_="\"$W/t\"" -DVAR_="\"$W/v\"" -o "$W/selftest" utils/selftest.c || exit 2
export ASAN_OPTIONS=detect_leaks=0
PATH="$W/bin:$PATH" "$W/selftest" "$@"
