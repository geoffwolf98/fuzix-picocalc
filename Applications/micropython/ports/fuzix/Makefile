# MicroPython for FUZIX on the Pico 2. R is the FUZIX tree, see build.sh.
include ../../py/mkenv.mk
QSTR_DEFS = qstrdefsport.h
MICROPY_ROM_TEXT_COMPRESSION = 1
include $(TOP)/py/py.mk
# This is instead of extmod/extmod.mk
SRC_EXTMOD_C = $(addprefix extmod/, modbinascii.c modhashlib.c modheapq.c modjson.c modos.c modplatform.c \
	modrandom.c modre.c modtime.c modvfs.c vfs.c vfs_blockdev.c vfs_posix.c vfs_posix_file.c vfs_reader.c virtpin.c)
SRC_QSTR += $(SRC_EXTMOD_C)
# FAT is not used, but modvfs.c wants its headers
FAT = -DFFCONF_H=\"lib/oofatfs/ffconf.h\"
PY_O += $(addprefix $(BUILD)/, $(SRC_EXTMOD_C:.c=.o))
SRC_LIB_LIBM_DBL_C = $(patsubst $(TOP)/%, %, $(wildcard $(TOP)/lib/libm_dbl/*.c))
# Of MicroPython, or it takes that of FUZIX
export MICROPY_GIT_TAG = v1.29.0
export MICROPY_GIT_HASH = 0fd6c57
# Its day
export SOURCE_DATE_EPOCH = 1787579045

CROSS_COMPILE = arm-none-eabi-
CPU = -mcpu=cortex-m33 -mthumb -mfloat-abi=soft
INC = -I. -I$(TOP) -I$(BUILD)
CFLAGS = $(CPU) -mword-relocations -std=gnu99 -Os -g -DNDEBUG -DFUZIX -ffunction-sections -fdata-sections -fno-strict-aliasing \
	-fomit-frame-pointer -w -isystem $(R)/Library/include -include port/port.h $(FAT) $(INC) $(CFLAGS_EXTRA)
SFLAGS = $(CPU)
SRC_C = main.c port/port.c shared/readline/readline.c shared/runtime/pyexec.c \
	shared/timeutils/timeutils.c shared/runtime/gchelper_native.c $(SRC_LIB_LIBM_DBL_C)
SRC_QSTR += main.c port/port.c shared/readline/readline.c shared/runtime/pyexec.c
OBJ = $(PY_O) $(addprefix $(BUILD)/, $(SRC_C:.c=.o))
LIBGCC = $(dir $(shell arm-none-eabi-gcc $(CPU) -print-libgcc-file-name))

all: $(BUILD)/python
# The stack grows down into python_more_stack, so nothing may come after it
$(BUILD)/python: $(OBJ)
	sh $(R)/Target/ld-relocs.sh $(R)/Library/libs/crt0_armm0.o $(OBJ) -o $@.debug --gc-sections -u python_more_stack -L$(R)/Library/libs -lcarmm0 \
		-pie -static -no-dynamic-linker -z max-page-size=4 -L$(LIBGCC) -lgcc -T $(R)/Library/elfexe32.ld --no-export-dynamic
	arm-none-eabi-nm -n $@.debug | awk '/ python_more_stack$$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$$/ {print "after the stack: " $$0; e = 1} END {exit e || !f}'
	arm-none-eabi-strip -o $@ $@.debug
	arm-none-eabi-size $@
include $(TOP)/py/mkrules.mk
