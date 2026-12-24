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
	$K/syscall_fs3.c $K/syscall_other.c" || exit 2
dd if=/dev/zero of="$W/new" bs=512 count=8000 2>/dev/null
"$S/mkfs" "$W/new" 64 8000 > "$W/mkfs" 2>&1 || { cat "$W/mkfs"; exit 2; }
bad=0
for seed in $(seq 1 ${SEEDS:-30}); do
	cp "$W/new" "$W/img"
	"$W/fs" "$W/img" $seed ${STEPS:-4000} > "$W/out" 2>&1 || { echo "seed $seed:"; tail -n 4 "$W/out"; bad=$((bad+1)); continue; }
	yes | timeout 10 "$S/fsck" "$W/img" > "$W/fsck" 2>&1
	if grep -v "^Device\|^Pass\|^Done\|Checking\|^$" "$W/fsck" | grep -q "${WORRY:-[Ff]ix\|[Bb]ad\|wrong\|lost\|not free\|[Mm]issing\|incorrect\|duplicate}"; then
		echo "seed $seed, fsck:"; head -n 8 "$W/fsck"; bad=$((bad+1))
	fi
done
[ -n "$SHOW" ] && cat "$W/out" "$W/fsck"
echo "$bad of ${SEEDS:-30} seeds failed"
[ $bad = 0 ]
