#!/bin/sh
# strace, lsof and fuser, with the kernel's trace.c, for programs that only pretend to
# make system calls. Needs gcc -m32.
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; K=$P/../..
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
sed "/PRIMASK\|cpsi/d; s/uint32_t ps;/uint32_t ps = 0;/" "$K/cpu-armm0/cpu.h" > "$W/cpu.h"
CC="${CC:-gcc} -m32 -g -O1 -funsigned-char -w -no-pie -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE"
$CC -fno-builtin -DTOTALMEM=336 -DPICO_RP2350=1 -I"$W" -I"$P" -I"$K/include" -I"$K/cpu-armm0" -I"$K/platform" \
	-c kern.c -o "$W/kern.o" || exit 2
mkdir "$W/fz" && cp "$P/../../../Library/include/proc.h" "$W/fz"
for t in strace lsof fuser; do
	sed 's/^#include "..\/pico_ioctl.h"/#include "pico_ioctl.h"/' "$P/utils/$t.c" > "$W/$t.c"
	$CC -I"$P" -I"$W/fz" -D_GNU_SOURCE -Dmain=tool -Dopen=t_open -Dioctl=t_ioctl -Dgetpid=t_getpid -Dkill=t_kill -Dfcntl=t_fcntl \
		-Dstat=t_stat -Dopendir=t_opendir -Dreaddir=t_readdir -Dclosedir=t_closedir -c "$W/$t.c" -o "$W/$t.o" || exit 2
	$CC -c -D_GNU_SOURCE user.c -o "$W/user.o" && $CC "$W/kern.o" "$W/$t.o" "$W/user.o" -o "$W/$t" || exit 2
done
bad=0
check() {
	name=$1; shift
	"$@" > "$W/out" 2>&1
	if diff -u "expect/$name" "$W/out" > "$W/diff"; then echo "ok: $name"
	elif [ -n "$MAKE_EXPECT" ]; then cp "$W/out" "expect/$name"; echo "written: $name"
	else echo "FAIL: $name"; cat "$W/diff"; bad=1; fi
}
check strace "$W/strace" -p 20
check strace-children "$W/strace" -f -p 20
check strace-count "$W/strace" -c -f -p 20
check strace-some "$W/strace" -e open,pipe -p 20
check strace-slow env SLOW=1 "$W/strace" -c -p 20
check lsof "$W/lsof"
check lsof-file "$W/lsof" /etc/passwd
check fuser "$W/fuser" -v /etc/passwd /dev/tty1 /none
check fuser-disk "$W/fuser" -m /
exit $bad
