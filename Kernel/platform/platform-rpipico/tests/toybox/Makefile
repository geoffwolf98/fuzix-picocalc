# The program that runs the tests on the PicoCalc. Needs FUZIX_ROOT and ARMM0_CPU
ROOT = $(FUZIX_ROOT)
LIBS = $(ROOT)/Library/libs
CC = arm-none-eabi-gcc $(ARMM0_CPU)
GCCLIB = $(dir $(shell arm-none-eabi-gcc -mthumb -mcpu=cortex-m33 -mfloat-abi=soft -print-libgcc-file-name))

testing: testing.c
	$(CC) -Wall -Os -ffunction-sections -fdata-sections -fno-strict-aliasing -fomit-frame-pointer \
		-fno-builtin -isystem $(ROOT)/Library/include -c -o testing.o $<
	cd $(ROOT)/Applications/util && sh $(ROOT)/Target/ld-relocs.sh $(CURDIR)/testing.o $(LIBS)/crt0_armm0.o \
		-o $(CURDIR)/testing -L$(LIBS) -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
		-L$(GCCLIB) -lgcc -T $(ROOT)/Library/elfexe32.ld --no-export-dynamic -Bstatic
	arm-none-eabi-strip $@
