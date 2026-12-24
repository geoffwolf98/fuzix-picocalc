ROOT=../../../..
FUZIX_ROOT=$(ROOT)
USERCPU=armm0
VERBOSE=1
include $(FUZIX_ROOT)/Target/rules.$(USERCPU)

UTILS = picoctl.c picogpio.c dmesg.c loader.c clear.c file.c top.c font.c beep.c sdspeed.c selftest.c
UTILSBIN = $(UTILS:.c=)

.PHONY: all clean

# levee, the vi clone, using whatever size the screen is
LEVEE = $(ROOT)/Applications/levee
LEVEESRC = beep blockio display doscall editcor exec find flexcall gemcall \
	globals insert main misc modify move rmxcall ucsd undo unixcall wildargs
LEVEEOBJ = $(LEVEESRC:%=vi-%.o)

all: $(UTILSBIN) vi

vi-%.o: $(LEVEE)/%.c $(LEVEE)/levee.h
	$(CC) $(CFLAGS) $(CCOPTS) -c -DVT52=0 -DANSI=1 -DWINSIZE=1 -DSIZE=12288 -o $@ $<

vi: $(LEVEEOBJ)
	$(LINKER) $(CRT0) $^ -o $@ $(LINKER_OPT) $(LINKER_TAIL)
	$(STRIP) $(STRIP_OPT) $@

clean:
	rm -f *.o
	rm -f $(UTILSBIN) vi

$(UTILSBIN): %: %.o
	$(LINKER) $(CRT0) $^ -o $@ $(LINKER_OPT) $(LINKER_TAIL)
	$(STRIP) $(STRIP_OPT) $@

%.o: %.c
	$(CC) $(CFLAGS) $(CCOPTS) -c $<
