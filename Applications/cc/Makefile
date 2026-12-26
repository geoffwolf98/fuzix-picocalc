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
# On top of the 4 kB that every program has
STACK_cc = 4096
STACK_cpp = 12288
STACK_cc0 = 4096
STACK_cc1 = 49152
STACK_cc2 = 32768
STACK_ld = 4096

all: $(PARTS:%=$(BUILD)/%)

$(BUILD)/pp/%.o: cpp/%.c $(wildcard cpp/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -w -c -o $@ $<

$(BUILD)/%.o: src/%.c $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -w -c -o $@ $<

$(BUILD)/stack-%.o: src/stack.c src/stack.h Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DCC_DEVICE -DCC_STACK=$(STACK_$*) -c -o $@ $<

# Nothing may come after cc_more_stack
.SECONDEXPANSION:
$(PARTS:%=$(BUILD)/%): $(BUILD)/%: $$(addsuffix .o,$$(addprefix $(BUILD)/,$$(OBJ_$$*))) $(BUILD)/stack-%.o
	$(LINKER) $(CRT0) $^ $(TEST) -o $@.debug --gc-sections -u cc_more_stack $(LINKER_OPT)
	arm-none-eabi-nm -n $@.debug | awk '/ cc_more_stack$$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$$/ {print "after the stack: " $$0; e = 1} END {exit e || !f}'
	$(STRIP) -o $@ $@.debug
