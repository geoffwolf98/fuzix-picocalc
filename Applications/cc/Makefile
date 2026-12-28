# The C compiler for the device: cc, and the parts that it runs. BUILD is where
# the results go. See README.md.
ROOT ?= ../..
USERCPU = armm0
include $(ROOT)/Target/rules.$(USERCPU)
BUILD ?= build

PARTS = cc cpp cc0 cc1 cc2 ld

OBJ_cc = cc
OBJ_cpp = pp/cpp pp/hash pp/main pp/token1 pp/token2
OBJ_cc0 = frontend
OBJ_cc1 = body declaration enum error expression header idxdata initializer label lex main \
	primary stackframe storage struct switch symbol tree type type_iterator volatile target-armm33
OBJ_cc2 = backend backend-armm33
OBJ_ld = ld
# How much stack each needs
STACK_cc = 8192
STACK_cpp = 16384
STACK_cc0 = 8192
STACK_cc1 = 53248
STACK_cc2 = 36864
STACK_ld = 8192

all: $(PARTS:%=$(BUILD)/%)

$(BUILD)/pp/%.o: cpp/%.c $(wildcard cpp/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -w -c -o $@ $<

$(BUILD)/%.o: src/%.c $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -w -c -o $@ $<

$(BUILD)/stack-%.o: src/stack.c src/stack.h Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -c -o $@ $<

.SECONDEXPANSION:
$(PARTS:%=$(BUILD)/%): $(BUILD)/%: $$(addsuffix .o,$$(addprefix $(BUILD)/,$$(OBJ_$$*))) $(BUILD)/stack-%.o
	STACK=$(STACK_$*) $(LINKER) $(CRT0) $^ $(TEST) -o $@.debug --gc-sections $(LINKER_OPT)
	$(STRIP) -o $@ $@.debug
