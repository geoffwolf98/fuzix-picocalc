#!/bin/sh
# Build RESCUE.IMG, a small read only filesystem to copy to /FUZIX on the SD
# card. FUZIX starts from it when FUZIX.IMG is missing or can't be used. It has
# the commands that are not commented out in update-flash.sh, and its own
# start-up files from etc/rescue. Run after a build.
set -e
cd "$(dirname "$0")"
sed -e 's/^FSSIZE=2547/FSSIZE=8191/' \
    -e 's/^IMG=filesystem.img/IMG=RESCUE.IMG/' \
    -e 's|^bget etc/rc$|bget etc/rescue/rc|' \
    -e 's,^bget .*/etc-files/motd$,bget etc/rescue/motd,' \
    -e 's,^bget etc/\(rc.halt\|rc.reboot\)$,bget etc/rescue/\1,' update-flash.sh > RESCUE.tmp
trap 'rm -f RESCUE.tmp' EXIT
[ "$(grep -c '^bget etc/rescue/' RESCUE.tmp)" = 4 ] || { echo "update-flash.sh has changed"; exit 1; }
sh RESCUE.tmp
