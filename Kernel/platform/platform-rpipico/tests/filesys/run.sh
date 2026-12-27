#!/bin/sh
# Test the kernel's file system code on this computer. Needs gcc -m32, and
# Standalone/mkfs and fsck from a build.
# SEEDS=n STEPS=n for a longer test, KERNEL=dir for another kernel's sources.
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; K=${KERNEL:-$P/../..}; S=$P/../../../Standalone
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
# Leave out the ARM instructions for interrupts
sed "/PRIMASK\|cpsi/d; s/uint32_t ps;/uint32_t ps = 0;/" "$K/cpu-armm0/cpu.h" > "$W/cpu.h"
sh -c "${CC:-gcc} -m32 -funsigned-char -w -g -O1 -fno-builtin -fno-stack-protector -no-pie -fno-pic \
	-DTOTALMEM=256 -DPICO_RP2350=1 -I$W -I$P -I$K/include -I$K/cpu-armm0 -I$K/platform \
	-o $W/fs fs.c none.c $K/filesys.c $K/devio.c $K/inode.c $K/blk512.c $K/syscall_fs.c $K/syscall_fs2.c \
	$K/syscall_fs3.c $K/syscall_other.c $P/devfatfs.c $P/fatfs.c $P/fatimg.c" || exit 2
dd if=/dev/zero of="$W/new" bs=512 count=8000 2>/dev/null
"$S/mkfs" "$W/new" 64 8000 > "$W/mkfs" 2>&1 || { cat "$W/mkfs"; exit 2; }
# The second one is made like /tmp in /etc/rc
dd if=/dev/zero of="$W/new2" bs=512 count=6720 2>/dev/null
"$S/mkfs" "$W/new2" 96 6720 > "$W/mkfs" 2>&1 || { cat "$W/mkfs"; exit 2; }
one() {
	D=$W/$1; mkdir "$D"
	cp "$W/new" "$D/img"; cp "$W/new2" "$D/img2"
	"$W/fs" "$D/img" $1 ${STEPS:-4000} "$D/img2" > "$D/out" 2>&1 || { echo "seed $1:"; tail -n 4 "$D/out"; touch "$D/bad"; }
	for i in img img2; do
		[ -e "$D/bad" ] && break
		yes | timeout 20 "$S/fsck" "$D/$i" > "$D/fsck" 2>&1
		if grep -v "^Device\|^Pass\|^Done\|Checking\|^$" "$D/fsck" | grep -q "${WORRY:-[Ff]ix\|[Bb]ad\|wrong\|lost\|not free\|[Mm]issing\|incorrect\|duplicate\|Zap\|detached}"; then
			echo "seed $1, fsck of $i:"; head -n 8 "$D/fsck"; touch "$D/bad"
		fi
	done
	[ -n "$SHOW" ] && cat "$D/out" "$D/fsck"
	rm -f "$D/img" "$D/img2"
}
# A few seeds at once
for seed in $(seq 1 ${SEEDS:-30}); do
	one $seed &
	[ $((seed % ${JOBS:-6})) = 0 ] && wait
done
wait
bad=$(ls "$W"/*/bad 2>/dev/null | wc -l)
echo "$bad of ${SEEDS:-30} seeds failed"
[ $bad = 0 ]
