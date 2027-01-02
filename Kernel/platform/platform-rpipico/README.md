# The Raspberry Pi Pico port

> **Using a PicoCalc?** Follow the [main README](../../../README.md). There,
> FUZIX runs from a file on a FAT32 card. Most of this page is about the
> original port to a bare Pico, with a serial console and the filesystem in
> flash or on its own SD card partition.

## Introduction

The Raspberry Pi Pico is a very small and very cheap microcontroller board based
around the Raspberry Pi Foundation's RP2040 chip. It's got two Cortex-M0+ cores,
2MB of onboard NAND flash which can be used for code via a demand-paging system,
and 264kB of RAM.

The Fuzix port runs with the root filesystem on
NAND, and with an optional SD card on the second SPI interface for anything
else. It supports both console over UART and it'll also pretend to be a USB
serial device. There's enough memory to run four or five processes at once, and
you can enable swapping to the SD card for up to 15.

## Configuration

Out of the box:

- /dev/hda is the NAND flash, containing the root filesystem. It can be
  partitioned but there's no real point, so it isn't.

- /dev/hdb is the SD card. Fuzix understands DOS partition tables. It's not hot
  swappable as the SD card is only probed at boot time.

If you have an SD card reader, connect the SD card to the following pins:

        Pico pin     RP2040 pin    SD card pin
        --------------------------------------
           16           12            MISO
           17           13             CS
           19           14            SCK
           20           15            MOSI

Remember to also connect the SD card's GND to any Raspberry Pico GND pin and Vcc
to 3.3V. Not 5V, or it won't work.

![Wiring diagram](doc/wiring.jpg)

The console is accessible either via UART0 (at 115200 baud) or by connecting the
Pico up via USB to a PC, at which point it'll present itself as a standard USB
CDC serial device.

**Note:** There's a small delay at startup if USB is connected to attempt to
print full boot startup. There's a chance that startup message will still be
missed. Either press return few times to get login prompt, or press `y` or `n`
in case `fsck` is trying to ask you to check filesystem on startup. You can also
try to increase `DEV_USB_INIT_TIMEOUT` if you're missing startup messages on
powerup.

By default FUZIX sets up 1 UART and 4 USB consoles. You can change it in
`config.h` (see NUM_DEV_TTY_USB).

At startup system will automatically choose USB as boot console if it's
connected, otherwise boot will print on UART0.

On a PicoCalc the first consoles are its own screen and keyboard, and the kernel does
not look for a computer on the USB cable. Build it with `cmake -DUSB_CONSOLE=ON` to have
that: it then waits up to 5 seconds at each start, and if a computer is connected the
first consoles are there.

You can force certain configuration by passwing boot command line. For example:
`tty=usb1,uart0,usb0`

## Building and installation

### Prerequisites

The following utils need to be installed:

- arm-none-eabi-gcc
- arm-none-eabi-binutils
- arm-none-eabi-gcc-newlib
- make
- cmake
- git

### Building

You do not need to install the [Raspberry Pi Pico
SDK](https://www.raspberrypi.org/documentation/pico/getting-started/), up to
date version will be pulled automatically from git.

To build Pico and Pico W image, run: `make TARGET=rpipico SUBTARGET=pico_w
diskimage` To build Pico 2 and Pico 2 W, run: `make TARGET=rpipico
SUBTARGET=pico2 diskimage`

Go to `Kernel/platform/platform-rpipico`. You will see `build/fuzix.uf2` and
`filesystem.uf2`.

### Installing Kernel

- Push and hold the BOOTSEL button as you plug usb into your computer.
- Copy `build/fuzix.uf2` onto the storage device. After copying is done, Pico
  will restart into FUZIX.
- To update the kernel, repeat the same procedure.

### Installing filesystem onto flash

The Pico's built-in NAND flash is supported, appearing as `/dev/hda` insize
Fuzix (the SD card is on `/dev/hdb`).  It's mapped via the Dhara FTL library, so
you get proper wear levelling.  The FTL library requires empty flash sectors to
work efficiently; the Fuzix filesystem has trim support, so the FTL library gets
notified when sectors become free, but if the filesystem gets very full and
Dhara runs out it can get extremely slow as it constantly does garbage
collection.

To flash the image either:

- Follow the same steps as for the kernel using `filesystem.uf2` file.
- Using picotool
  - Connect a terminal to UART 0 on the Pico.
  - Copy `filesystem.ftl` to the board by executing `picotool load
    filesystem.ftl -t bin -o 0x10018000`.

### Using a file on a FAT32 SD card

The root filesystem can be an ordinary file on a FAT32 card, so the card does
not need repartitioning and can keep its other contents. Run `./mkfatimg.sh`,
make a directory `FUZIX` on the card and copy `FUZIX.IMG` into it.

        File                  Device
        --------------------------------------------------------
        /FUZIX/FUZIX.IMG      /dev/hda   root filesystem
        /FUZIX/SWAP.IMG       /dev/hdb   swap (optional)
        /FUZIX/RESCUE.IMG     /dev/hdc   read only rescue root (optional)

The rescue image is used as root if `FUZIX.IMG` is missing or unusable. Run
`./mkrescue.sh` to make it (4 MB). It is read only, and its welcome text says how
to check and mount `FUZIX.IMG` from there. FUZIX
only ever writes inside these files, and in this mode the card itself is not
available as a device. If neither root image exists, the partition scheme below
is used instead.

`tests/run.py` tests this on the host, using card images in ordinary files.

### Using SD card partitions

This is the older way, and the PicoCalc does not need it. If the card has no
`/FUZIX` image, the kernel looks for its root filesystem on the second
partition of an MBR partitioned card. Filesystems can be up to 32MB.

## Userland

For the Pico 2, the programs and the library are built for its Cortex-M33
(`ARMM0_CPU` in the Makefile), without the floating point unit: the kernel does
not save its registers. Such programs do not run on the first Pico.

For the Pico, Fuzix runs generic Cortex M0 ELF pie binaries, which are
theoretically portable to other ARM or Cortex devices, but this hasn't been
tried yet. There's 64kB available for both code and data, or 388kB with swap
in the PSRAM; the system call interface uses `svc`.

The Pico's mask ROM contains many useful routines which can be used instead of
libgcc, which would reduce the binary size. This hasn't been done yet because it
would render the binaries non-portable.

`/bin/busybox` is one program with 39 names (`man busybox`), only for commands that FUZIX
did not have: `gzip`, `patch`, `printf`, `bc`, `nc`, `stat`, `hexdump` and others. To add one:
its source goes to `utils/busybox`, its name into `applets.h` and an `ln` into `update-flash.sh`.
What it needs of BusyBox's own library is in `lib.c` and `lib2.c`, written again. Test it against
the original by adding lines to `tests/busybox/commands`.

There's a Forth interpreter as `fforth` (use capital letters) and some games are
in `/usr/games`.

## Swap

On the PicoCalc, FUZIX swaps to the 8 MB PSRAM of the mainboard. That needs no
setup: `dmesg` shows a line `PSRAM:` with the speed that was found to work, and
`free` shows the swap space. The rest of this section is for other boards.

Out of the box, Fuzix runs in swapless mode. This gives enough memory to run
most normal programs (you can use `free` to see how much you have left). If you
want more, you can enable swapping to the SD card.

On a FAT32 card, use a file called `/FUZIX/SWAP.IMG` of up to 2048kB, and
`swapon /dev/hdb 4096` for the full size. This has not been tested on a device
yet.

With partitions, create a partition of up to 2048kB (4096 blocks) on the SD card.
Then use the `swapon` command to enable swap. You can see swap usage with
`free`.

```
# fdisk -l
                      START                  END
Device    Boot  Head Sector Cylinder   Head Sector Cylinder  Type  Sector count

/dev/hdb1        33      3        0     38      6        1    83          4096
/dev/hdb2        38      7        1     58      8       18    83         65536
# swapon /dev/hdb1 4096
# free
         total         used         free
Mem:       160           56          104
Swap:     2048            0         2048
# 
```

You can't turn swap off again.

You probably can swap to the NAND flash, but it's a terrible idea.

## Programs in flash

On a Pico 2 the code of often used programs can stay in the flash, behind the
kernel. It then takes no memory, is not swapped, and starts without reading the
SD card. The list is in `flash.mk`. After building the kernel in a folder and the
programs, and before making the image:

    make flashprogs BUILD=folder

writes `folder/fuzix-flash.uf2`, to use in place of `fuzix.uf2`, and marks the
files of those programs. Each is still a complete program on the disk, which is
used if the flash has another version (`dmesg` says so). `picoctl programs` lists
what is in the flash.

## /tmp in memory

On the PicoCalc the part of the PSRAM that swap leaves free is a disk of 3360 kB,
`/dev/hdd` (`ramdisk.c`). `/etc/rc` puts an empty filesystem on it at each start
and mounts it as `/tmp`, so **what is in `/tmp` is gone when you switch off**. For
temporary files that have to stay, there is `/var/tmp` on the card.

## Memory protection

On a Pico 2 a program can reach only its own memory, and read the flash
(`protect.c`, `protect.S`). It runs without the processor's rights and on a stack
pointer of its own. The kernel's memory, other programs, all devices and the settings
of the protection are out of its reach: trying ends it with SIGSEGV and a message in
`dmesg`. The original Pico does not have this.

## Memory map

For a Pico 2 W with Wi-Fi (`TOTALMEM=392`). The sizes change a little with each version.
With scroll back on the screens (`-DSCROLLBACK=ON`) it is 364 KB for programs, and 25 KB more for the kernel's data.

| Address | Size | What |
|---|---|---|
| **RAM, 520 KB** | | |
| `0x20000000` | 15 KB | the kernel's code that has to be fast, or can not run from the flash |
| `0x20003CA0` | 5 KB | the kernel's data with a value at the start |
| `0x20005220` | 392 KB | programs. The one that runs is always at the bottom |
| `0x20067220` | 40 KB | the network's buffers. After `wifi disable` they are for programs, too |
| `0x20071220` | 58.5 KB | the rest of the kernel's data: screens, disk buffers, tables |
| `0x2007FC28` | 1 KB | free. If the kernel gets bigger, take 4 KB from `TOTALMEM` |
| `0x20080000` | 8 KB | the stacks of the two cores |
| **Flash, 4 MB** | | |
| `0x10000000` | 408 KB | the kernel |
| `0x10066130` | 40 KB | room for it to grow |
| `0x10070000` | 1227 KB | programs in flash |
| `0x101A2C00` | 2.4 MB | not used by FUZIX. A loader has its place here |
| **PSRAM of the PicoCalc, 8 MB** | | |
| `0` | 4800 KB | swap |
| `0x4B0000` | 3360 KB | `/tmp` |
| `0x7F8000` | 32 KB | not used |
| **Registers** | | |
| `0x40000000` | | the devices of the chip, only for the kernel |
| `0xE0000000` | | the processor's own, only for the kernel |

In its part of the RAM a program has, from the bottom up: 1.5 KB that the kernel keeps
about it (with the kernel's stack while it works for it), code, data, its stack, and
the memory it asked for with `malloc`. The code of a program in flash is not there.

A program has 4 KB of stack, or what its file says: that is the size of `PT_GNU_STACK` in
the ELF header, which `STACK=bytes` in front of `Target/ld-relocs.sh` or `cc -z
stack-size=bytes` puts there. The processor stops it when it uses more, and `dmesg` says so.
Files without that entry, from before version 1.8, have 4 KB and are not checked.

## Issues

There are many.

## Postscript

dg@cowlark.com

