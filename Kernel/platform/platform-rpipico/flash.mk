# Programs that run from the flash (Pico 2 only): their code takes no memory and
# starts at once. Each is still a complete program on the disk too, which is used
# if the kernel has another version. Empty: all programs run from the disk.
# Next to each there has to be the .relocs file that its link made.
FLASH_PROGRAMS = \
	../../../Applications/V7/cmd/sh/fsh \
	../../../Applications/util/ls \
	utils/sshd \
	utils/ssh \
	utils/bbcbasic \
	utils/lua \
	utils/python \
	utils/awk/awk \
	utils/vi \
	utils/less \
	utils/top
