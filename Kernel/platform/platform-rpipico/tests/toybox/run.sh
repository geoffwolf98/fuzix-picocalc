#!/bin/sh
# The tests of Toybox on a PicoCalc. The tests are read and converted here, they run there,
# as user 100 and in /tmp/tb1.
#
# run.sh TOYBOX/tests 'command for the PicoCalc' [-n folder with new programs] name...
#
# The command gets what to do as its argument, as in: run.sh ... 'ssh root@192.168.0.43' ls mv
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$1; ssh=$2; shift 2
new=
[ "$1" = -n ] && { new=$2; shift 2; }
[ -x "$here/testing" ] || { echo "first: make -C $here"; exit 1; }
work=$(mktemp -d)
mkdir -p "$work/tbt/new"
python3 -I "$here/convert.py" "$src" "$work/tbt" "$@"
mv "$work/tbt/LEFT_OUT" "$work"
cp "$here/testing" "$work/tbt/new"
[ -z "$new" ] || cp -l "$new"/* "$work/tbt/new" 2>/dev/null || cp "$new"/* "$work/tbt/new"
tar --format=ustar -C "$work" -cf "$work/tbt.tar" tbt
$ssh 'cd /tmp; rm -rf tbt tb1; cat >tbt.tar; tar -xf tbt.tar; rm tbt.tar
chmod 755 tbt tbt/new tbt/new/*; PATH=/tmp/tbt/new:$PATH; export PATH
for i in tbt/*; do test -f $i && echo /tmp/$i; done >tbt/new/names
testing -r /tmp/tb1 `cat tbt/new/names`; cat /tmp/tb1/log >&2' <"$work/tbt.tar" 2>"$work/log"
echo "What failed is in $work/log, what was left out in $work/LEFT_OUT"
