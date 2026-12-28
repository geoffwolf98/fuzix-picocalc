ROOT=../../../..
FUZIX_ROOT=$(ROOT)
USERCPU=armm0
VERBOSE=1
# As in the Makefile above this. Give it SUBTARGET=pico2_w
ifneq (,$(filter pico2 pico2_w,$(SUBTARGET)))
ARMM0_CPU ?= -mcpu=cortex-m33 -mfloat-abi=soft -mword-relocations
endif
include $(FUZIX_ROOT)/Target/rules.$(USERCPU)

UTILS = picoctl.c picogpio.c dmesg.c loader.c off.c watch.c clear.c file.c top.c font.c beep.c sdspeed.c speed.c battery.c lowbat.c cardcheck.c wifi.c ftpd.c netstat.c bench.c bigtest.c picokeys.c memhog.c less.c selftest.c strace.c lsof.c fuser.c sftp-server.c md5sum.c nohup.c reset.c
UTILSBIN = $(UTILS:.c=)

.PHONY: all clean

# levee, the vi clone, using whatever size the screen is
LEVEE = $(ROOT)/Applications/levee
LEVEESRC = beep blockio display doscall editcor exec find flexcall gemcall \
	globals insert main misc modify move rmxcall ucsd undo unixcall wildargs
LEVEEOBJ = $(LEVEESRC:%=vi-%.o)

# awk, from BusyBox
AWKOBJ = awk/awk.o awk/compat.o awk/regex.o

all: $(UTILSBIN) vi awk/awk adduser ssh sshd scp bbcbasic lua python frotz wget cc-build/files

# All of them again when the library has changed
$(UTILSBIN) vi awk/awk adduser ssh sshd scp bbcbasic lua python frotz wget: $(wildcard $(ROOT)/Library/libs/*armm0.a)

# Dropbear
SSH = $(ROOT)/Applications/ssh
SSHSRC = $(SSH)/build.sh $(wildcard $(SSH)/*.h $(SSH)/port/* $(SSH)/src/*.[ch]) $(ROOT)/Applications/netd/gethostbyname.c

ssh: $(SSHSRC)
	rm -rf ssh-build
	bash $(SSH)/build.sh client $(CURDIR)/ssh-build
	cp ssh-build/ssh $@
	cp ssh-build/ssh.relocs .

sshd: $(SSHSRC)
	rm -rf sshd-build
	bash $(SSH)/build.sh server $(CURDIR)/sshd-build
	cp sshd-build/sshd $@
	cp sshd-build/sshd.relocs .

scp: $(SSHSRC)
	rm -rf scp-build
	bash $(SSH)/build.sh scp $(CURDIR)/scp-build
	cp scp-build/scp $@
	cp scp-build/scp.relocs .

# BBC BASIC and Lua
BBC = $(ROOT)/Applications/bbcbasic
LUA = $(ROOT)/Applications/lua

bbcbasic: $(BBC)/build.sh $(wildcard $(BBC)/src/* $(BBC)/port/* $(ROOT)/Applications/graph/*.[ch]) $(LUA)/port/format.c
	rm -rf bbcbasic-build
	sh $(BBC)/build.sh $(CURDIR)/bbcbasic-build
	cp bbcbasic-build/bbcbasic $@
	cp bbcbasic-build/bbcbasic.relocs .

lua: $(LUA)/build.sh $(wildcard $(LUA)/src/* $(LUA)/port/*)
	rm -rf lua-build
	sh $(LUA)/build.sh $(CURDIR)/lua-build
	cp lua-build/lua $@
	cp lua-build/lua.relocs .

# MicroPython
PY = $(ROOT)/Applications/micropython

python: $(PY)/build.sh $(wildcard $(PY)/ports/fuzix/* $(PY)/ports/fuzix/port/*)
	rm -rf python-build
	sh $(PY)/build.sh $(CURDIR)/python-build
	cp python-build/python $@
	cp python-build/python.relocs .

# Frotz
FROTZ = $(ROOT)/Applications/frotz

frotz: $(FROTZ)/build.sh $(wildcard $(FROTZ)/src/* $(FROTZ)/port/*)
	rm -rf frotz-build
	sh $(FROTZ)/build.sh $(CURDIR)/frotz-build
	cp frotz-build/frotz $@
	cp frotz-build/frotz.relocs .

# wget, which is curl too
WEB = $(ROOT)/Applications/web

wget: $(WEB)/build.sh $(wildcard $(WEB)/*.[ch]) $(ROOT)/Applications/netd/gethostbyname.c
	rm -rf wget-build
	sh $(WEB)/build.sh $(CURDIR)/wget-build
	cp wget-build/wget $@
	cp wget-build/wget.relocs .

# The C compiler, with the headers and libraries for the image
CCOMP = $(ROOT)/Applications/cc

cc-build/files: $(CCOMP)/build.sh $(CCOMP)/pack.py $(CCOMP)/Makefile $(wildcard $(CCOMP)/src/* $(CCOMP)/cpp/* $(CCOMP)/include/* $(ROOT)/Applications/graph/*.[ch]) \
		$(wildcard $(ROOT)/Library/include/*.h $(ROOT)/Library/include/sys/*.h $(ROOT)/Library/libs/*armm0.[ao])
	sh $(CCOMP)/build.sh $(CURDIR)/cc-build

$(AWKOBJ): %.o: %.c awk/libbb.h awk/xregex.h
	$(CC) $(CFLAGS) $(CCOPTS) -w -Iawk -c -o $@ $<

awk/awk: $(AWKOBJ)
	$(LINKER) $(CRT0) $(filter %.o,$^) -o $@ --gc-sections -L$(ROOT)/Library/libs -lm$(USERCPU) $(LINKER_OPT) $(LINKER_TAIL)
	@arm-none-eabi-nm -n $@ | awk '$$3 == "awk_more_stack" { a = $$1; next } a && $$3 != "__bss_end" { exit 1 } a { exit 0 }' || \
		{ echo "awk_more_stack is not at the end"; rm $@; exit 1; }
	$(STRIP) $(STRIP_OPT) $@

# adduser, addgroup, deluser and delgroup, from BusyBox: one program
USERSOBJ = $(patsubst %.c,%.o,$(wildcard users/*.c))

$(USERSOBJ): %.o: %.c users/libbb.h
	$(CC) $(CFLAGS) $(CCOPTS) -w -Iusers -c -o $@ $<

adduser: $(USERSOBJ)
	$(LINKER) $(CRT0) $(filter %.o,$^) -o $@ --gc-sections $(LINKER_OPT) $(LINKER_TAIL)
	$(STRIP) $(STRIP_OPT) $@

vi-%.o: $(LEVEE)/%.c $(LEVEE)/levee.h
	$(CC) $(CFLAGS) $(CCOPTS) -c -DVT52=0 -DANSI=1 -DWINSIZE=1 -DGROW=8192 -o $@ $<

vi: $(LEVEEOBJ)
	$(LINKER) $(CRT0) $(filter %.o,$^) -o $@ $(LINKER_OPT) $(LINKER_TAIL)
	$(STRIP) $(STRIP_OPT) $@

clean:
	rm -f *.o *.relocs awk/*.relocs
	rm -f $(UTILSBIN) vi awk/awk awk/*.o adduser users/*.o ssh sshd scp bbcbasic lua python frotz wget
	rm -rf wget-build ssh-build sshd-build scp-build bbcbasic-build lua-build python-build frotz-build

cardcheck: fatimg.o
fatimg.o: ../fatimg.c ../fatimg.h
	$(CC) $(CFLAGS) $(CCOPTS) -c $<

$(UTILSBIN): %: %.o
	$(LINKER) $(CRT0) $(filter %.o,$^) -o $@ $(LINKER_OPT) $(LINKER_TAIL)
	$(STRIP) $(STRIP_OPT) $@

%.o: %.c
	$(CC) $(CFLAGS) $(CCOPTS) -c $<
