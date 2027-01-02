# Programs that run from the flash (Pico 2 only): their code takes no memory and
# starts at once. Each is still a complete program on the disk too, which is used
# if the kernel has another version. Empty: all programs run from the disk.
# Next to each there has to be the .relocs file that its link made.
FLASH_PROGRAMS = \
	../../../Applications/V7/cmd/sh/fsh \
	../../../Applications/util/ls \
	utils/sshd \
	utils/ftpd \
	utils/ssh \
	utils/sftp-server \
	utils/scp \
	utils/bbcbasic \
	utils/lua \
	utils/python \
	utils/frotz \
	utils/eigenmath \
	utils/cc-build/cc \
	utils/cc-build/cpp \
	utils/cc-build/cc0 \
	utils/cc-build/cc1 \
	utils/cc-build/cc2 \
	utils/cc-build/ld \
	utils/awk/awk \
	utils/busybox/busybox \
	utils/vi \
	utils/less \
	utils/top \
	utils/strace \
	utils/wget \
	utils/lsof \
	utils/lowbat \
	../../../Applications/util/init \
	../../../Applications/util/fsck \
	../../../Applications/util/fsck-fuzix \
	../../../Applications/util/mount \
	../../../Applications/util/remount \
	../../../Applications/util/cat \
	../../../Applications/util/cp \
	../../../Applications/util/ps \
	../../../Applications/util/sort \
	../../../Applications/util/head \
	../../../Applications/util/tail \
	../../../Applications/util/wc \
	../../../Applications/util/rm \
	../../../Applications/util/mkdir \
	../../../Applications/util/df \
	../../../Applications/util/date \
	../../../Applications/util/kill \
	../../../Applications/util/more \
	../../../Applications/util/free \
	../../../Applications/util/tr \
	../../../Applications/util/cut \
	../../../Applications/util/uniq \
	../../../Applications/util/echo \
	../../../Applications/util/sleep \
	../../../Applications/util/du \
	../../../Applications/util/tee
