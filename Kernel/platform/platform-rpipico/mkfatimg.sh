#!/bin/sh
# Build FUZIX.IMG, a full size (32MB) root filesystem to copy to /FUZIX on a
# FAT32 SD card. Uses the file list in update-flash.sh, with the
# extra commands, manual pages and games that are commented out there. Run after a build.
set -e
cd "$(dirname "$0")"
sed -e 's/^FSSIZE=2547/FSSIZE=65535/' \
    -e 's/^IMG=filesystem.img/IMG=FUZIX.IMG/' \
    -e 's|mkfs ${IMG} 32 |mkfs ${IMG} 256 |' \
    -e '/^#cc-build\/files$/r utils/cc-build/files' \
    -e 's/^#\(bget\|chmod\|mkdir\|cd\|ln\) /\1 /' update-flash.sh | sh
