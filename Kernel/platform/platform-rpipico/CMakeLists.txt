cmake_minimum_required(VERSION 3.12)

# The driver of the Wi-Fi chip, version 2.0.0: the first one under the MIT licence. SDK
# 2.3.1 still has 1.1.1, which may only be used with chips of Raspberry Pi. Once the SDK
# has 2.0.0 or later, this can go. PICO_CYW43_DRIVER_PATH takes one from elsewhere
if (WIFI AND NOT PICO_CYW43_DRIVER_PATH AND NOT DEFINED ENV{PICO_CYW43_DRIVER_PATH})
	include(FetchContent)
	FetchContent_Declare(cyw43_driver
		GIT_REPOSITORY https://github.com/georgerobotics/cyw43-driver
		GIT_TAG bed438f119cfba03f75957fceb6a5623ef95e6d9)
	FetchContent_Populate(cyw43_driver)
	set(PICO_CYW43_DRIVER_PATH ${cyw43_driver_SOURCE_DIR})
endif()

# Pull in SDK (must be before project)
include(pico_sdk_import.cmake)

project(fuzix C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_BUILD_TYPE Debug)
# The programs' floating point registers are not saved, so the kernel may not
# use any
set(CMAKE_C_FLAGS_DEBUG "-O2 -g -fno-strict-aliasing -mgeneral-regs-only")
set(PICO_COPY_TO_RAM 1)
option(TOTALMEM "specify how much TOTALMEM is present" 0)

# No folder names of the computer that builds it in the kernel
add_compile_options(-ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}/=)

# version.c and sysinfoblk.h, for uname
file(STRINGS RELEASE FUZIX_RELEASE LIMIT_COUNT 1)
file(STRINGS ../../../version.mk FUZIX_VERSION REGEX "^export VERSION")
string(REGEX REPLACE ".*= *" "" FUZIX_VERSION "${FUZIX_VERSION}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS RELEASE)
execute_process(COMMAND make -C ../.. -W tools/makeversion TARGET=rpipico VERSION=${FUZIX_VERSION} "SUBVERSION=${FUZIX_RELEASE}" version.c include/sysinfoblk.h
	WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} COMMAND_ERROR_IS_FATAL ANY)

add_compile_definitions(
		PICO_HEAP_SIZE=0x0
		PICO_NO_BINARY_INFO=1
		PICO_TIME_DEFAULT_ALARM_POOL_DISABLED
    TOTALMEM=${TOTALMEM}
		)

pico_sdk_init()

include_directories(
	.
	../..
	../../dev
	../../include
	../../cpu-armm0
)

add_executable(fuzix
	devices.c
	devfatimg.c
	devfatfs.c
	fatfs.c
	fatimg.c
	flashprog.c
	klog.c
	preempt.c
	protect.c
	protect.S
	sysrq.c
	splash.c
	beep.c
	pcm.c
	devflash.c
	devsdspi.c
	lcdspi.c
	i2ckbd.c
	psram.c
	speed.c
	ramdisk.c
	devtty.c
	elf.c 
	main.c
	misc.c
	rawflash.c
	rawuart.c
	swapper.c
	trace.c
	tricks.S
	core1.c
	devgpio.c
	usbdescriptors.c
	../../dev/blkdev.c
	../../dev/mbr.c
	../../dev/devsd_discard.c
	../../dev/devsd.c
	../../lib/dhara/error.c
	../../lib/dhara/journal.c
	../../lib/dhara/map.c
	../../lib/hexdump.c
	../../blk512.c
	../../devio.c
	../../devsys.c
	../../filesys.c
	../../inode.c
	../../kdata.c
	../../cpu-armm0/lowlevel-armm0.c
	../../mm/malloc.c
	../../mm.c
	../../mm/memalloc_none.c
	../../process.c
	../../start.c
	../../swap.c
	../../syscall_execelf32.c
	../../syscall_exec.c
	../../syscall_fs.c
	../../syscall_fs2.c
	../../syscall_fs3.c
	../../syscall_other.c
	../../syscall_proc.c
	../../timer.c
	../../tty.c
	../../usermem.c
	../../version.c
	../../dev/net/net_native.c
	../../syscall_net.c
	../../network.c
)

pico_generate_pio_header(fuzix ${CMAKE_CURRENT_LIST_DIR}/psram.pio)

# What stays in the flash
pico_add_linker_script_override_path(fuzix ${CMAKE_CURRENT_LIST_DIR}/ld)

target_link_libraries(fuzix
	pico_stdlib
	pico_multicore
	hardware_flash
	hardware_spi
	hardware_i2c
	hardware_pwm
	hardware_pio
	tinyusb_device
)

# The picture at the start, with the version in it
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS mksplash.py)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/mksplash.py ${CMAKE_BINARY_DIR}/splash_data.h ${FUZIX_RELEASE}
	COMMAND_ERROR_IS_FATAL ANY)
target_include_directories(fuzix PRIVATE ${CMAKE_BINARY_DIR})

# cmake -DUSB_CONSOLE=ON: wait 5 seconds at the start for a computer on the USB cable, and
# if there is one then the first consoles are there, not on the PicoCalc's screen
option(USB_CONSOLE "Consoles over USB, if a computer is connected" OFF)
if (USB_CONSOLE)
	target_compile_definitions(fuzix PRIVATE CONFIG_USB_CONSOLE)
endif()

# cmake -DSCROLLBACK=ON: Shift+Up shows the last 200 lines of each screen. Takes 25 kB
# from the programs: with Wi-Fi use TOTALMEM=364 then, not 392
option(SCROLLBACK "Scroll back on the PicoCalc's screens" OFF)
if (SCROLLBACK)
	target_compile_definitions(fuzix PRIVATE CONFIG_SCROLLBACK)
endif()

# cmake -DWIFI=ON: the Wi-Fi chip of the Pico 2 W, on the second core
# In a folder of its own, beside the usual build:
#   PICO_SDK_FETCH_FROM_GIT= PICO_SDK_PATH=../build/_deps/pico_sdk-src \
#   cmake -DPICO_BOARD=pico2_w -DTOTALMEM=392 -DWIFI=ON ..
option(WIFI "Wi-Fi" OFF)
if (WIFI)
	target_sources(fuzix PRIVATE wifi.c wifilog.c wificonf.c netcore.c devnet.c devpty.c)
	target_compile_definitions(fuzix PRIVATE CONFIG_WIFI CYW43_PIO_CLOCK_DIV_DYNAMIC=1 PICO_CORE1_STACK_SIZE=0x1000)
	target_link_libraries(fuzix pico_cyw43_arch_lwip_poll pico_lwip_sntp)
endif()

pico_set_float_implementation(fuzix none)
pico_set_double_implementation(fuzix none)
pico_add_extra_outputs(fuzix)

