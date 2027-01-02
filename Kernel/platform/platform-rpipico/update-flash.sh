#!/bin/sh
set -e

# Lines that start with # and a command are only for the large image. This one
# has no room for them. See mkfatimg.sh.

IMG=filesystem.img

# /etc/release says what this image is
RELEASE=$(cat RELEASE)
cat > etc/release <<END
FUZIX for the PicoCalc $RELEASE
image:  $(date +%Y-%m-%d), from source $(git describe --always --dirty --exclude '*')
kernel: goes with fuzix.uf2 of $RELEASE
github.com/geoffwolf98/fuzix-picocalc
END

FSSIZE=2547

rm -f ${IMG}
../../../Standalone/mkfs ${IMG} 32 $FSSIZE
../../../Standalone/ucp ${IMG} > ${IMG}.log 2>&1 <<EOF || echo "ucp stopped" >> ${IMG}.log
cd /
mkdir bin
mkdir dev
mkdir etc
mkdir mnt
mkdir root
mkdir sd
mkdir tmp
mkdir usr
mkdir var
chmod 0755 /
chmod 0755 bin
chmod 0755 dev
chmod 0755 etc
chmod 01777 tmp
chmod 0755 usr
chmod 0755 var
chmod 0700 root
chmod 0700 sd

mkdir /usr/man
mkdir /usr/man/man1
mkdir /var/run
mkdir /var/tmp
chmod 01777 /var/tmp

cd /usr
mkdir lib
chmod 0755 lib

cd /
cd /dev
mknod tty   20666 512
mknod tty1  20660 513
mknod tty2  20660 514
mknod tty3  20660 515
mknod tty4  20660 516
mknod tty5  20660 517
mknod tty6  20660 518
mknod tty7  20660 519
mknod tty8  20660 520
mknod tty9  20660 521
mknod tty10 20660 522
mknod tty11 20660 523
mknod pty0  20600 2048
mknod pty1  20600 2049
mknod pty2  20600 2050
mknod pty3  20600 2051
mknod hda   60660 0
mknod hda1  60660 1
mknod hda2  60660 2
mknod hda3  60660 3
mknod hda4  60660 4
mknod hdb   60660 16
mknod hdc   60660 32
mknod hdd   60660 48
mknod sd    60600 64
mknod null  20666 1024
mknod kmem  20660 1025
mknod zero  20444 1026
mknod proc  20666 1027
mknod mem   20660 1028
mknod rtc   20600 1029
mknod sys   20644 1030
mknod i2c   20600 1031
mknod gpio  20600 1032
mknod audio 20666 1088
mknod klog  20644 1152

cd /
bget ../../../Applications/util/init init
chmod 755 init

cd /etc
bget ../../../Standalone/filesystem-src/etc-files/fstab
bget ../../../Standalone/filesystem-src/etc-files/group
bget etc/inittab
bget ../../../Standalone/filesystem-src/etc-files/motd
bget ../../../Standalone/filesystem-src/etc-files/mtab
bget etc/passwd
bget etc/release
bget etc/rc
bget etc/rc rc.good
bget etc/rc.wifi
bget etc/rc.halt
bget etc/rc.reboot
bget etc/termcap
chmod 0644 fstab
chmod 0644 group
chmod 0644 inittab
chmod 0644 motd
chmod 0644 mtab
chmod 0644 passwd
chmod 0644 release
chmod 0644 termcap
chmod 0755 rc
chmod 0755 rc.good
chmod 0755 rc.wifi
chmod 0755 rc.halt
chmod 0755 rc.reboot

cd /bin
bget ../../../Applications/util/banner
bget ../../../Applications/util/basename
bget ../../../Applications/util/bd
bget ../../../Applications/util/blkdiscard
bget ../../../Applications/util/cal
bget ../../../Applications/util/cat
bget ../../../Applications/util/chgrp
bget ../../../Applications/util/chmod
bget ../../../Applications/util/chown
bget ../../../Applications/util/cksum
bget ../../../Applications/util/cp
bget ../../../Applications/util/cut
bget ../../../Applications/util/date
bget ../../../Applications/util/dd
bget ../../../Applications/util/decomp16
bget ../../../Applications/util/df
bget ../../../Applications/util/dirname
bget ../../../Applications/util/dosread
bget ../../../Applications/util/du
bget ../../../Applications/util/echo
bget ../../../Applications/util/ed
bget ../../../Applications/util/env
bget ../../../Applications/util/false
bget ../../../Applications/util/fdisk
#bget ../../../Applications/util/fforth
bget ../../../Applications/util/free
bget ../../../Applications/util/fsck
bget ../../../Applications/util/fsck-fuzix
bget ../../../Applications/util/head
bget ../../../Applications/util/id
bget ../../../Applications/util/kill
bget ../../../Applications/util/killall
bget ../../../Applications/util/ll
bget ../../../Applications/util/logname
bget ../../../Applications/util/ls
bget ../../../Applications/util/man
#bget ../../../Applications/util/marksman
bget ../../../Applications/util/mkdir
bget ../../../Applications/util/mkfs
bget ../../../Applications/util/mkfifo
bget ../../../Applications/util/mknod
bget ../../../Applications/util/more
bget ../../../Applications/util/mount
bget ../../../Applications/util/od
bget ../../../Applications/util/pagesize
bget ../../../Applications/util/passwd
bget ../../../Applications/util/printenv
bget ../../../Applications/util/prtroot
bget ../../../Applications/util/ps
bget ../../../Applications/util/pwd
bget ../../../Applications/util/reboot
bget ../../../Applications/util/remount
bget ../../../Applications/util/rm
bget ../../../Applications/util/rmdir
bget ../../../Applications/util/setdate
bget ../../../Applications/util/setboot
bget ../../../Applications/util/sleep
bget ../../../Applications/util/ssh sash
bget ../../../Applications/util/sort
bget ../../../Applications/util/stty
bget ../../../Applications/util/substroot
bget ../../../Applications/util/sum
bget ../../../Applications/util/su
bget ../../../Applications/util/swapon
bget ../../../Applications/util/sync
bget ../../../Applications/util/tar
bget ../../../Applications/util/tee
bget ../../../Applications/util/tail
bget ../../../Applications/util/telinit
bget ../../../Applications/util/touch
bget ../../../Applications/util/tr
bget ../../../Applications/util/true
bget ../../../Applications/util/umount
bget ../../../Applications/util/uniq
bget ../../../Applications/util/uptime
bget ../../../Applications/util/uud
bget ../../../Applications/util/uue
bget ../../../Applications/util/wc
bget ../../../Applications/util/which
bget ../../../Applications/util/who
bget ../../../Applications/util/whoami
bget ../../../Applications/util/write
bget ../../../Applications/util/xargs
bget ../../../Applications/util/yes
#bget ../../../Applications/util/border
#bget ../../../Applications/util/chmem
#bget ../../../Applications/util/cu
#bget ../../../Applications/util/factor
#bget ../../../Applications/util/gpiotool
#bget ../../../Applications/util/groups
#bget ../../../Applications/util/kbdrate
#bget ../../../Applications/util/labelfs
#bget ../../../Applications/util/manscan
#bget ../../../Applications/util/mode
bget ../../../Applications/util/seq
#bget ../../../Applications/util/size
#bget ../../../Applications/util/tget
bget ../../../Applications/util/uname
bget ../../../Applications/MWC/cmd/expr
#bget ../../../Applications/MWC/cmd/m4
#bget ../../../Applications/MWC/cmd/make
#bget ../../../Applications/MWC/cmd/almanac
#bget ../../../Applications/MWC/cmd/calendar
#bget ../../../Applications/MWC/cmd/units
bget utils/picoctl
bget utils/dmesg
bget utils/loader
bget utils/off
bget utils/clear
bget utils/file
bget utils/awk/awk
bget utils/busybox/busybox
bget utils/nohup
bget utils/reset
bget utils/top
bget utils/watch
bget utils/font
bget utils/beep
#bget utils/sdspeed
#bget utils/speed
#bget utils/picokeys
#bget utils/memhog
bget utils/battery
#bget utils/lowbat
#bget utils/cardcheck
#bget utils/wifi
#bget ../../../Applications/netd/ping
#bget ../../../Applications/netd/telnet
#bget ../../../Applications/netd/htget
#bget ../../../Applications/netd/ifconfig
#bget utils/ftpd
#bget utils/scp
#bget utils/sftp-server
#bget utils/fm
#bget utils/fast
#bget utils/strace
#bget utils/lsof
#bget utils/fuser
#bget utils/md5sum
#bget utils/wget
#bget utils/netstat
#bget utils/ssh
#bget utils/sshd
#bget utils/bbcbasic
#bget utils/lua
#bget utils/python
#bget utils/frotz
#bget utils/play
#bget utils/eigenmath
#bget utils/teletext
#bget utils/cc-build/cc
#bget utils/bench
bget utils/selftest
bget utils/vi
#bget ../../../Applications/util/vile
#bget ../../../Applications/util/fleamacs
bget utils/less

chmod 0755 banner
chmod 0755 basename
chmod 0755 bd
chmod 0755 blkdiscard
chmod 0755 cal
chmod 0755 cat
chmod 0755 chgrp
chmod 0755 chmod
chmod 0755 chown
chmod 0755 cksum
chmod 0755 cp
chmod 0755 cut
chmod 0755 date
chmod 0755 dd
chmod 0755 decomp16
chmod 0755 df
chmod 0755 dirname
chmod 0755 dosread
chmod 0755 du
chmod 0755 echo
chmod 0755 ed
chmod 0755 env
chmod 0755 false
chmod 0755 fdisk
#chmod 0755 fforth
chmod 0755 free
chmod 0755 fsck
chmod 0755 fsck-fuzix
chmod 0755 head
chmod 0755 id
chmod 0755 kill
chmod 0755 killall
chmod 0755 ll
chmod 0755 logname
chmod 0755 ls
chmod 0755 man
#chmod 0755 marksman
chmod 0755 mkdir
chmod 0755 mkfs
chmod 0755 mkfifo
chmod 0755 mknod
chmod 0755 more
chmod 0755 mount
chmod 0755 od
chmod 0755 pagesize
chmod 0755 passwd
chmod 0755 printenv
chmod 0755 prtroot
chmod 0755 ps
chmod 0755 pwd
chmod 0755 reboot
chmod 0755 remount
chmod 0755 rm
chmod 0755 rmdir
chmod 0755 setdate
chmod 0775 setboot
chmod 0755 sleep
chmod 0755 sash
chmod 0755 sort
chmod 0755 stty
chmod 0755 substroot
chmod 0755 sum
chmod 0755 su
chmod 0755 swapon
chmod 0755 sync
chmod 0755 tar
chmod 0755 tee
chmod 0755 tail
chmod 0755 telinit
chmod 0755 touch
chmod 0755 tr
chmod 0755 true
chmod 0755 umount
chmod 0755 uniq
chmod 0755 uptime
chmod 0755 uud
chmod 0755 uue
chmod 0755 wc
chmod 0755 which
chmod 0755 who
chmod 0755 whoami
chmod 0755 write
chmod 0755 xargs
chmod 0755 yes
#chmod 0755 border
#chmod 0755 chmem
#chmod 0755 cu
#chmod 0755 factor
#chmod 0755 gpiotool
#chmod 0755 groups
#chmod 0755 kbdrate
#chmod 0755 labelfs
#chmod 0755 manscan
#chmod 0755 mode
chmod 0755 seq
#chmod 0755 size
#chmod 0755 tget
chmod 0755 uname
chmod 0755 expr
#chmod 0755 m4
#chmod 0755 make
#chmod 0755 almanac
#chmod 0755 calendar
#chmod 0755 units
chmod 0755 file
chmod 0755 awk
chmod 0755 busybox
chmod 0755 nohup
chmod 0755 reset
chmod 0755 top
chmod 0755 watch
chmod 0755 font
chmod 0755 beep
#chmod 0755 sdspeed
#chmod 0755 speed
#chmod 0755 picokeys
#chmod 0755 memhog
chmod 0755 battery
#chmod 0755 lowbat
#chmod 0755 cardcheck
#chmod 0755 wifi
#chmod 0755 ping
#chmod 0755 telnet
#chmod 0755 htget
#chmod 0755 ifconfig
#chmod 0755 ftpd
#chmod 0755 scp
#chmod 0755 sftp-server
#chmod 0755 fm
#chmod 0755 fast
#chmod 0755 strace
#chmod 0755 lsof
#chmod 0755 fuser
#chmod 0755 md5sum
#ln md5sum sha256sum
#chmod 0755 wget
#ln wget curl
#chmod 0755 netstat
#chmod 0755 ssh
#chmod 0755 sshd
#chmod 0755 bbcbasic
#chmod 0755 lua
#chmod 0755 python
#chmod 0755 frotz
#chmod 0755 play
#chmod 0755 eigenmath
#chmod 0755 teletext
#chmod 0755 cc
#ln ifconfig ipconfig
#chmod 0755 bench
chmod 0755 selftest
chmod 0755 picoctl
chmod 0755 dmesg
chmod 0755 loader
chmod 0755 off
chmod 0755 clear
chmod 0755 vi
#chmod 0755 vile
#chmod 0755 fleamacs
chmod 0755 less
ln clear cls
ln reset tset
#ln fleamacs emacs
ln cp mv
ln busybox adduser
ln busybox addgroup
ln busybox deluser
ln busybox delgroup
ln busybox strings
ln busybox paste
ln busybox fold
ln busybox expand
ln busybox unexpand
ln busybox nl
ln busybox tac
ln busybox printf
ln busybox nice
ln busybox timeout
ln busybox readlink
ln busybox realpath
ln busybox mktemp
ln busybox truncate
ln busybox stat
ln busybox tree
ln busybox shuf
ln busybox dos2unix
ln busybox unix2dos
ln busybox hexdump
ln busybox hd
ln busybox xxd
ln busybox patch
ln busybox gzip
ln busybox gunzip
ln busybox zcat
ln busybox bc
ln busybox nc
ln busybox cmp
ln busybox grep
ln busybox egrep
ln busybox fgrep
ln busybox sed
ln busybox find
ln busybox diff
ln cp ln
ln reboot halt
ln reboot shutdown

bget ../../../Applications/V7/cmd/sh/sh
chmod 0755 sh
bget ../../../Applications/V7/cmd/sh/fsh
chmod 0755 fsh

bget ../../../Applications/V7/cmd/ac
bget ../../../Applications/V7/cmd/accton
bget ../../../Applications/V7/cmd/at
bget ../../../Applications/V7/cmd/atrun
bget ../../../Applications/V7/cmd/col
bget ../../../Applications/V7/cmd/comm
bget ../../../Applications/V7/cmd/cron
bget ../../../Applications/V7/cmd/crypt
#bget ../../../Applications/V7/cmd/dc
bget ../../../Applications/V7/cmd/dd
bget ../../../Applications/V7/cmd/deroff
bget ../../../Applications/V7/cmd/diff3
bget ../../../Applications/V7/cmd/diffh
bget ../../../Applications/V7/cmd/ed
bget ../../../Applications/V7/cmd/join
bget ../../../Applications/V7/cmd/look
bget ../../../Applications/V7/cmd/makekey
bget ../../../Applications/V7/cmd/mesg
bget ../../../Applications/V7/cmd/newgrp
bget ../../../Applications/V7/cmd/pg
bget ../../../Applications/V7/cmd/pr
bget ../../../Applications/V7/cmd/ptx
bget ../../../Applications/V7/cmd/rev
bget ../../../Applications/V7/cmd/split
bget ../../../Applications/V7/cmd/su
bget ../../../Applications/V7/cmd/sum
bget ../../../Applications/V7/cmd/test
bget ../../../Applications/V7/cmd/time
bget ../../../Applications/V7/cmd/tsort
bget ../../../Applications/V7/cmd/tty
bget ../../../Applications/V7/cmd/wall
chmod 0755 ac
chmod 0755 accton
chmod 0755 at
chmod 0755 atrun
chmod 0755 col
chmod 0755 comm
chmod 0755 cron
chmod 0755 crypt
#chmod 0755 dc
chmod 0755 dd
chmod 0755 deroff
chmod 0755 diff3
chmod 0755 diffh
chmod 0755 ed
chmod 0755 join
chmod 0755 look
chmod 0755 makekey
chmod 0755 mesg
chmod 0755 newgrp
chmod 0755 pg
chmod 0755 pr
chmod 0755 ptx
chmod 0755 rev
chmod 0755 split
chmod 0755 su
chmod 0755 sum
chmod 0755 test
chmod 0755 time
chmod 0755 tsort
chmod 0755 tty
chmod 0755 wall

ln vi levee
ln test [

cd /usr/man/man1
bget ../../../Applications/levee/levee.1
chmod 0644 levee.1
#bget man/cp.1
#chmod 0644 cp.1
#bget ../../../Applications/util/cu.1
#chmod 0644 cu.1
#bget ../../../Applications/util/date.1
#chmod 0644 date.1
#bget ../../../Applications/util/man.1
#chmod 0644 man.1
#bget ../../../Applications/util/mkdir.1
#chmod 0644 mkdir.1
#bget man/mv.1
#chmod 0644 mv.1
#bget ../../../Applications/util/ps.1
#chmod 0644 ps.1
#bget ../../../Applications/util/size.1
#chmod 0644 size.1
#bget ../../../Applications/util/substroot.1
#chmod 0644 substroot.1
#bget ../../../Applications/V7/cmd/at.1
#chmod 0644 at.1
#bget ../../../Applications/V7/cmd/col.1
#chmod 0644 col.1
#bget ../../../Applications/V7/cmd/comm.1
#chmod 0644 comm.1
#bget ../../../Applications/V7/cmd/crypt.1
#chmod 0644 crypt.1
#bget ../../../Applications/V7/cmd/dc.1
#chmod 0644 dc.1
#bget ../../../Applications/V7/cmd/dd.1
#chmod 0644 dd.1
#bget ../../../Applications/V7/cmd/deroff.1
#chmod 0644 deroff.1
#bget man/diff.1
#chmod 0644 diff.1
#bget ../../../Applications/V7/cmd/diff3.1
#chmod 0644 diff3.1
#bget ../../../Applications/V7/cmd/join.1
#chmod 0644 join.1
#bget ../../../Applications/V7/cmd/look.1
#chmod 0644 look.1
#bget ../../../Applications/V7/cmd/mesg.1
#chmod 0644 mesg.1
#bget ../../../Applications/V7/cmd/newgrp.1
#chmod 0644 newgrp.1
#bget ../../../Applications/V7/cmd/pr.1
#chmod 0644 pr.1
#bget ../../../Applications/V7/cmd/ptx.1
#chmod 0644 ptx.1
#bget ../../../Applications/V7/cmd/rev.1
#chmod 0644 rev.1
#bget ../../../Applications/V7/cmd/split.1
#chmod 0644 split.1
#bget ../../../Applications/V7/cmd/su.1
#chmod 0644 su.1
#bget ../../../Applications/V7/cmd/sum.1
#chmod 0644 sum.1
#bget ../../../Applications/V7/cmd/test.1
#chmod 0644 test.1
#bget man/time.1
#chmod 0644 time.1
#bget ../../../Applications/V7/cmd/tsort.1
#chmod 0644 tsort.1
#bget ../../../Applications/V7/cmd/sh/sh.1
#chmod 0644 sh.1
#bget man/beep.1
#bget man/play.1
#bget man/eigenmath.1
#bget man/teletext.1
#bget man/sdspeed.1
#bget man/speed.1
#bget man/sd.1
#chmod 0644 sdspeed.1
#chmod 0644 speed.1
#chmod 0644 sd.1
#bget man/battery.1
#bget man/lowbat.1
#chmod 0644 lowbat.1
#bget man/cardcheck.1
#chmod 0644 cardcheck.1
#bget man/picokeys.1
#bget man/memhog.1
#bget man/wifi.1
#bget man/ftpd.1
#bget man/scp.1
#bget man/sftp-server.1
#bget man/fm.1
#bget man/fast.1
#bget man/strace.1
#bget man/lsof.1
#bget man/fuser.1
#bget man/md5sum.1
#bget man/wget.1
#bget man/curl.1
#bget man/netstat.1
#bget man/sshd.1
#bget man/graph.1
#chmod 0644 graph.1
#bget man/bbcbasic.1
#bget man/lua.1
#bget man/python.1
#bget man/cc.1
#bget man/bench.1
#bget man/less.1
#chmod 0644 battery.1
#chmod 0644 picokeys.1
#chmod 0644 memhog.1
#chmod 0644 wifi.1
#chmod 0644 ftpd.1
#chmod 0644 scp.1
#chmod 0644 sftp-server.1
#chmod 0644 fm.1
#chmod 0644 fast.1
#chmod 0644 strace.1
#chmod 0644 lsof.1
#chmod 0644 fuser.1
#chmod 0644 md5sum.1
#ln md5sum.1 sha256sum.1
#chmod 0644 wget.1
#chmod 0644 curl.1
#chmod 0644 netstat.1
#chmod 0644 sshd.1
#chmod 0644 bbcbasic.1
#chmod 0644 lua.1
#chmod 0644 python.1
#chmod 0644 cc.1
#chmod 0644 bench.1
#chmod 0644 less.1
#bget man/selftest.1
#chmod 0644 selftest.1
#chmod 0644 beep.1
#chmod 0644 play.1
#chmod 0644 eigenmath.1
#chmod 0644 teletext.1
#bget man/clear.1
#chmod 0644 clear.1
#bget man/dmesg.1
#chmod 0644 dmesg.1
#bget man/emacs.1
#chmod 0644 emacs.1
#bget man/file.1
#bget man/nohup.1
#chmod 0644 nohup.1
#bget man/reset.1
#chmod 0644 reset.1
#bget man/busybox.1
#chmod 0644 busybox.1
#ln busybox.1 strings.1
#ln busybox.1 paste.1
#ln busybox.1 fold.1
#ln busybox.1 expand.1
#ln busybox.1 unexpand.1
#ln busybox.1 nl.1
#ln busybox.1 tac.1
#ln busybox.1 printf.1
#ln busybox.1 nice.1
#ln busybox.1 timeout.1
#ln busybox.1 readlink.1
#ln busybox.1 realpath.1
#ln busybox.1 mktemp.1
#ln busybox.1 truncate.1
#ln busybox.1 stat.1
#ln busybox.1 tree.1
#ln busybox.1 shuf.1
#ln busybox.1 dos2unix.1
#ln busybox.1 unix2dos.1
#bget man/gzip.1
#chmod 0644 gzip.1
#ln gzip.1 gunzip.1
#ln gzip.1 zcat.1
#bget man/bc.1
#chmod 0644 bc.1
#bget man/patch.1
#chmod 0644 patch.1
#bget man/nc.1
#chmod 0644 nc.1
#bget man/hexdump.1
#chmod 0644 hexdump.1
#ln hexdump.1 hd.1
#ln hexdump.1 xxd.1
#bget man/adduser.1
#chmod 0644 adduser.1
#ln adduser.1 addgroup.1
#ln adduser.1 deluser.1
#ln adduser.1 delgroup.1
#bget man/awk.1
#chmod 0644 awk.1
#chmod 0644 file.1
#bget man/font.1
#chmod 0644 font.1
#bget man/loader.1
#chmod 0644 loader.1
#bget man/off.1
#chmod 0644 off.1
#bget man/watch.1
#chmod 0644 watch.1
#bget man/picocalc.1
#chmod 0644 picocalc.1
#bget man/top.1
#chmod 0644 top.1
#bget man/vi.1
#chmod 0644 vi.1
#bget man/ls.1
#chmod 0644 ls.1
#bget man/ll.1
#chmod 0644 ll.1
#bget man/ln.1
#chmod 0644 ln.1
#bget man/rm.1
#chmod 0644 rm.1
#bget man/rmdir.1
#chmod 0644 rmdir.1
#bget man/touch.1
#chmod 0644 touch.1
#bget man/chmod.1
#chmod 0644 chmod.1
#bget man/chown.1
#chmod 0644 chown.1
#bget man/chgrp.1
#chmod 0644 chgrp.1
#bget man/find.1
#chmod 0644 find.1
#bget man/du.1
#chmod 0644 du.1
#bget man/df.1
#chmod 0644 df.1
#bget man/pwd.1
#chmod 0644 pwd.1
#bget man/basename.1
#chmod 0644 basename.1
#bget man/dirname.1
#chmod 0644 dirname.1
#bget man/which.1
#chmod 0644 which.1
#bget man/mkfifo.1
#chmod 0644 mkfifo.1
#bget man/mknod.1
#chmod 0644 mknod.1
#bget man/cat.1
#chmod 0644 cat.1
#bget man/more.1
#chmod 0644 more.1
#bget man/pg.1
#chmod 0644 pg.1
#bget man/head.1
#chmod 0644 head.1
#bget man/tail.1
#chmod 0644 tail.1
#bget man/grep.1
#chmod 0644 grep.1
#ln grep.1 egrep.1
#ln grep.1 fgrep.1
#bget man/sed.1
#chmod 0644 sed.1
#bget man/sort.1
#chmod 0644 sort.1
#bget man/uniq.1
#chmod 0644 uniq.1
#bget man/cut.1
#chmod 0644 cut.1
#bget man/tr.1
#chmod 0644 tr.1
#bget man/wc.1
#chmod 0644 wc.1
#bget man/tee.1
#chmod 0644 tee.1
#bget man/cmp.1
#chmod 0644 cmp.1
#bget man/diffh.1
#chmod 0644 diffh.1
#bget man/cksum.1
#chmod 0644 cksum.1
#bget man/od.1
#chmod 0644 od.1
#bget man/xargs.1
#chmod 0644 xargs.1
#bget man/banner.1
#chmod 0644 banner.1
#bget man/m4.1
#chmod 0644 m4.1
#bget man/make.1
#chmod 0644 make.1
#bget man/echo.1
#chmod 0644 echo.1
#bget man/expr.1
#chmod 0644 expr.1
#bget man/seq.1
#chmod 0644 seq.1
#bget man/sleep.1
#chmod 0644 sleep.1
#bget man/true.1
#chmod 0644 true.1
#bget man/yes.1
#chmod 0644 yes.1
#bget man/env.1
#chmod 0644 env.1
#bget man/printenv.1
#chmod 0644 printenv.1
#bget man/factor.1
#chmod 0644 factor.1
#bget man/cal.1
#chmod 0644 cal.1
#bget man/calendar.1
#chmod 0644 calendar.1
#bget man/almanac.1
#chmod 0644 almanac.1
#bget man/units.1
#chmod 0644 units.1
#bget man/uptime.1
#chmod 0644 uptime.1
#bget man/free.1
#chmod 0644 free.1
#bget man/uname.1
#chmod 0644 uname.1
#bget man/kill.1
#chmod 0644 kill.1
#bget man/killall.1
#chmod 0644 killall.1
#bget man/shutdown.1
#chmod 0644 shutdown.1
#bget man/sync.1
#chmod 0644 sync.1
#bget man/telinit.1
#chmod 0644 telinit.1
#bget man/mount.1
#chmod 0644 mount.1
#bget man/umount.1
#chmod 0644 umount.1
#bget man/remount.1
#chmod 0644 remount.1
#bget man/prtroot.1
#chmod 0644 prtroot.1
#bget man/fsck.1
#chmod 0644 fsck.1
#bget man/fdisk.1
#chmod 0644 fdisk.1
#bget man/swapon.1
#chmod 0644 swapon.1
#bget man/blkdiscard.1
#chmod 0644 blkdiscard.1
#bget man/bd.1
#chmod 0644 bd.1
#bget man/pagesize.1
#chmod 0644 pagesize.1
#bget man/stty.1
#chmod 0644 stty.1
#bget man/tty.1
#chmod 0644 tty.1
#bget man/tget.1
#chmod 0644 tget.1
#bget man/id.1
#chmod 0644 id.1
#bget man/whoami.1
#chmod 0644 whoami.1
#bget man/groups.1
#chmod 0644 groups.1
#bget man/who.1
#chmod 0644 who.1
#bget man/passwd.1
#chmod 0644 passwd.1
#bget man/write.1
#chmod 0644 write.1
#bget man/wall.1
#chmod 0644 wall.1
#bget man/ac.1
#chmod 0644 ac.1
#bget man/accton.1
#chmod 0644 accton.1
#bget man/atrun.1
#chmod 0644 atrun.1
#bget man/tar.1
#chmod 0644 tar.1
#bget man/decomp16.1
#chmod 0644 decomp16.1
#bget man/uue.1
#chmod 0644 uue.1
#bget man/uud.1
#chmod 0644 uud.1
#bget man/dosread.1
#chmod 0644 dosread.1
#bget man/ed.1
#chmod 0644 ed.1
#bget man/vile.1
#chmod 0644 vile.1
#bget man/fsh.1
#chmod 0644 fsh.1
#bget man/ssh.1
#chmod 0644 ssh.1
#bget man/sash.1
#chmod 0644 sash.1
#bget man/fforth.1
#chmod 0644 fforth.1
#bget man/gpiotool.1
#chmod 0644 gpiotool.1
#bget man/picoctl.1
#chmod 0644 picoctl.1
#bget man/mode.1
#chmod 0644 mode.1
#bget man/border.1
#chmod 0644 border.1
#bget man/kbdrate.1
#chmod 0644 kbdrate.1
#bget man/marksman.1
#chmod 0644 marksman.1
#bget man/manscan.1
#chmod 0644 manscan.1
#ln clear.1 cls.1
#ln reset.1 tset.1
#ln emacs.1 fleamacs.1
#ln true.1 false.1
#ln shutdown.1 halt.1
#ln shutdown.1 reboot.1
#ln fsck.1 fsck-fuzix.1
#ln whoami.1 logname.1
#cd /usr/man
#mkdir man6
#cd /usr/man/man6
#bget man/adventures.6
#chmod 0644 adventures.6
#bget man/advent.6
#chmod 0644 advent.6
#bget man/advint.6
#chmod 0644 advint.6
#bget man/qrun.6
#chmod 0644 qrun.6
#bget man/z1.6
#chmod 0644 z1.6
#bget man/arithmetic.6
#chmod 0644 arithmetic.6
#bget man/backgammon.6
#chmod 0644 backgammon.6
#bget man/cowsay.6
#chmod 0644 cowsay.6
#bget man/dopewars.6
#chmod 0644 dopewars.6
#bget man/fish.6
#chmod 0644 fish.6
#bget man/fortune.6
#chmod 0644 fortune.6
#bget man/frotz.6
#chmod 0644 frotz.6
#bget man/hamurabi.6
#chmod 0644 hamurabi.6
#bget man/invaders.6
#chmod 0644 invaders.6
#bget man/moo.6
#chmod 0644 moo.6
#bget man/startrek.6
#chmod 0644 startrek.6
#bget man/ttt.6
#chmod 0644 ttt.6
#bget man/wump.6
#chmod 0644 wump.6
#ln adventures.6 adv01.6
#ln adventures.6 adv02.6
#ln adventures.6 adv03.6
#ln adventures.6 adv04.6
#ln adventures.6 adv05.6
#ln adventures.6 adv06.6
#ln adventures.6 adv07.6
#ln adventures.6 adv08.6
#ln adventures.6 adv09.6
#ln adventures.6 adv10.6
#ln adventures.6 adv11.6
#ln adventures.6 adv12.6
#ln adventures.6 adv13.6
#ln adventures.6 adv14a.6
#ln adventures.6 adv14b.6
#ln adventures.6 myst01.6
#ln adventures.6 myst02.6
#ln adventures.6 myst03.6
#ln adventures.6 myst04.6
#ln adventures.6 myst05.6
#ln adventures.6 myst06.6
#ln adventures.6 myst07.6
#ln adventures.6 myst08.6
#ln adventures.6 myst09.6
#ln adventures.6 myst10.6
#ln adventures.6 myst11.6
#ln z1.6 z2.6
#ln z1.6 z3.6
#ln z1.6 z4.6
#ln z1.6 z5.6
#ln z1.6 z8.6
#cd /usr/man
#mkdir man8
#cd man8
#bget man/init.8
#chmod 0644 init.8
#bget ../../../Applications/util/chmem.8
#chmod 0644 chmem.8
#bget ../../../Applications/util/labelfs.8
#chmod 0644 labelfs.8
#bget ../../../Applications/util/mkfs.8
#chmod 0644 mkfs.8
#bget ../../../Applications/util/setboot.8
#chmod 0644 setboot.8
#bget ../../../Applications/util/setdate.8
#chmod 0644 setdate.8
#bget ../../../Applications/V7/cmd/cron.8
#chmod 0644 cron.8
#bget ../../../Applications/V7/cmd/makekey.8
#chmod 0644 makekey.8

cd /usr/lib
bget ../../../Library/libs/liberror.txt
bget ../../../Applications/util/tchelp
#bget utils/bigtest
chmod 0644 liberror.txt
chmod 0755 tchelp
#chmod 0755 bigtest

cd /usr
mkdir games
cd /usr/games
#bget ../../../Applications/games/adv01
#bget ../../../Applications/games/adv02
#bget ../../../Applications/games/adv03
#bget ../../../Applications/games/adv04
#bget ../../../Applications/games/adv05
#bget ../../../Applications/games/adv06
#bget ../../../Applications/games/adv07
#bget ../../../Applications/games/adv08
#bget ../../../Applications/games/adv09
#bget ../../../Applications/games/adv10
#bget ../../../Applications/games/adv11
#bget ../../../Applications/games/adv12
#bget ../../../Applications/games/adv13
#bget ../../../Applications/games/adv14a
#bget ../../../Applications/games/adv14b
#bget ../../../Applications/games/advint
#bget ../../../Applications/games/cowsay
#bget ../../../Applications/games/fortune
#bget ../../../Applications/games/fortune.dat
#bget ../../../Applications/games/hamurabi
#bget ../../../Applications/games/myst01
#bget ../../../Applications/games/myst02
#bget ../../../Applications/games/myst03
#bget ../../../Applications/games/myst04
#bget ../../../Applications/games/myst05
#bget ../../../Applications/games/myst06
#bget ../../../Applications/games/myst07
#bget ../../../Applications/games/myst08
#bget ../../../Applications/games/myst09
#bget ../../../Applications/games/myst10
#bget ../../../Applications/games/myst11
#bget ../../../Applications/games/qrun
#bget ../../../Applications/games/startrek
#bget ../../../Applications/games/z1
#bget ../../../Applications/games/z2
#bget ../../../Applications/games/z3
#bget ../../../Applications/games/z4
#bget ../../../Applications/games/z5
#bget ../../../Applications/games/z8
#bget ../../../Applications/cursesgames/invaders

#chmod 0755 adv01
#chmod 0755 adv02
#chmod 0755 adv03
#chmod 0755 adv04
#chmod 0755 adv05
#chmod 0755 adv06
#chmod 0755 adv07
#chmod 0755 adv08
#chmod 0755 adv09
#chmod 0755 adv10
#chmod 0755 adv11
#chmod 0755 adv12
#chmod 0755 adv13
#chmod 0755 adv14a
#chmod 0755 adv14b
#chmod 0755 advint
#chmod 0755 cowsay
#chmod 0755 fortune
#chmod 0644 fortune.dat
#chmod 0755 hamurabi
#chmod 0755 myst01
#chmod 0755 myst02
#chmod 0755 myst03
#chmod 0755 myst04
#chmod 0755 myst05
#chmod 0755 myst06
#chmod 0755 myst07
#chmod 0755 myst08
#chmod 0755 myst09
#chmod 0755 myst10
#chmod 0755 myst11
#chmod 0755 qrun
#chmod 0755 startrek
#chmod 0755 z1
#chmod 0755 z2
#chmod 0755 z3
#chmod 0755 z4
#chmod 0755 z5
#chmod 0755 z8
#chmod 0755 invaders
#bget ../../../Applications/games/dopewars
#chmod 0755 dopewars
#bget ../../../Applications/V7/games/arithmetic
#chmod 0755 arithmetic
#bget ../../../Applications/V7/games/backgammon
#chmod 0755 backgammon
#bget ../../../Applications/V7/games/fish
#chmod 0755 fish
#bget ../../../Applications/V7/games/wump
#chmod 0755 wump
#bget ../../../Applications/MWC/cmd/moo
#chmod 0755 moo
#bget ../../../Applications/MWC/cmd/ttt
#chmod 0755 ttt

#bget ../../../Applications/cave/advent
#chmod 0755 advent

cd /usr/games
mkdir lib
cd lib
#bget ../../../Applications/cave/advent.db
#chmod 0644 advent.db

cd /usr/lib
#mkdir /etc/ssl
#chmod 0755 /etc/ssl
#cd /etc/ssl
#bget ../../../Applications/web/roots
#chmod 0644 roots
#cd /usr/lib
#mkdir trek
#chmod 0711 trek
cd /usr/lib
bget ../../../Applications/MWC/cmd/makemacros
bget ../../../Applications/MWC/cmd/makeactions
chmod 0644 makemacros
chmod 0644 makeactions
#mkdir bbcbasic
#cd /usr/lib/bbcbasic
#bget ../../../Applications/bbcbasic/lib/arraylib.bbc
#chmod 0644 arraylib.bbc
#bget ../../../Applications/bbcbasic/lib/datelib.bbc
#chmod 0644 datelib.bbc
#bget ../../../Applications/bbcbasic/lib/stringlib.bbc
#chmod 0644 stringlib.bbc
#bget ../../../Applications/bbcbasic/lib/fnusing.bbc
#chmod 0644 fnusing.bbc
#bget ../../../Applications/bbcbasic/examples/guess.bas
#chmod 0644 guess.bas
#bget ../../../Applications/bbcbasic/examples/shapes.bas
#chmod 0644 shapes.bas
#bget ../../../Applications/bbcbasic/examples/tune.bas
#chmod 0644 tune.bas
#bget ../../../Applications/bbcbasic/examples/sieve.bas
#chmod 0644 sieve.bas
#bget ../../../Applications/bbcbasic/examples/README
#chmod 0644 README
#bget ../../../Applications/bbcbasic/examples/hanoi.bas
#chmod 0644 hanoi.bas
#bget ../../../Applications/bbcbasic/examples/saucer.bas
#chmod 0644 saucer.bas
#bget ../../../Applications/bbcbasic/examples/illusion.bas
#chmod 0644 illusion.bas
#bget ../../../Applications/bbcbasic/examples/squares.bas
#chmod 0644 squares.bas
#bget ../../../Applications/bbcbasic/examples/scarab.bas
#chmod 0644 scarab.bas
#bget ../../../Applications/bbcbasic/examples/wheel.bas
#chmod 0644 wheel.bas
#bget ../../../Applications/bbcbasic/examples/asteroid.bas
#chmod 0644 asteroid.bas
#bget ../../../Applications/bbcbasic/examples/bomb.bas
#chmod 0644 bomb.bas
#bget ../../../Applications/bbcbasic/examples/patterns.bas
#chmod 0644 patterns.bas
#bget ../../../Applications/bbcbasic/examples/starwars.bas
#chmod 0644 starwars.bas
#cd /usr/lib
#cd /usr/lib/trek
#bget ../../../Applications/games/startrek.doc
#bget ../../../Applications/games/startrek.fatal
#bget ../../../Applications/games/startrek.intro
#bget ../../../Applications/games/startrek.logo
#chmod 0755 startrek.doc
#chmod 0755 startrek.fatal
#chmod 0755 startrek.intro
#chmod 0755 startrek.logo

#cc-build/files
EOF

# ucp carries on after an error, such as a full disk
if [ -s ${IMG}.log ]; then
	sort ${IMG}.log | uniq -c
	rm ${IMG} ${IMG}.log
	echo "${IMG} is not complete: deleted"
	exit 1
fi
rm ${IMG}.log

../../../Standalone/fsck -a ${IMG}
