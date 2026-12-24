# FUZIX on the PicoCalc

[FUZIX](https://github.com/EtchedPixels/FUZIX) is a small Unix. This version
runs on a [ClockworkPi PicoCalc](https://github.com/clockworkpi/PicoCalc) with
a standard Raspberry Pi Pico 2 W, using the PicoCalc's own screen, keyboard and
SD card slot.

**The SD card stays an ordinary FAT32 card.** FUZIX lives in one file on it,
`/FUZIX/FUZIX.IMG`. There is nothing to partition, nothing to write to a raw
device, and your other files and programs stay where they are.

> Work in progress. Keep a copy of anything on the card that matters to you.

## What you need

- A PicoCalc with a Raspberry Pi Pico 2 W. No other board has been tested.
- An SD card formatted as FAT32, with about 35 MB free.
- A Linux computer to build it. There are no ready made downloads yet.

## Build

On Debian or Ubuntu:

```console
$ sudo apt-get install cmake gcc-arm-none-eabi libnewlib-arm-none-eabi \
      libstdc++-arm-none-eabi-newlib byacc automake git make
$ make TARGET=rpipico SUBTARGET=pico2_w diskimage
$ make -C Kernel/platform/platform-rpipico/build
$ cd Kernel/platform/platform-rpipico
$ ./mkfatimg.sh
```

The first build downloads the Raspberry Pi Pico SDK. The last step makes the
full 32 MB image. You need two files from `Kernel/platform/platform-rpipico`:

| File | What it is |
|---|---|
| `build/fuzix.uf2` | the kernel |
| `FUZIX.IMG` | the filesystem: commands, manual pages, games, your files |

## Install

**1. Copy the filesystem.** Make a folder called `FUZIX` at the top of the SD
card and copy `FUZIX.IMG` into it, like any other file.

**2. Install the kernel**, in one of these ways:

- **With a multi-boot loader**, such as
  [uf2loader](https://github.com/pelrun/uf2loader): copy `fuzix.uf2` to
  `/pico2-apps` on the SD card and choose it from the menu. This is the way
  that is used and tested.
- **Straight onto the Pico:** hold BOOTSEL while connecting its USB cable to a
  computer, then copy `fuzix.uf2` to the drive that appears. This replaces
  whatever is on the Pico now, including a loader.

**3. Start it** and log in as `root`. There is no password.

The card should then look like this. Only `FUZIX.IMG` is required in `/FUZIX`.

```
/FUZIX/FUZIX.IMG      the filesystem
/FUZIX/LOG.TXT        kernel messages from the last four starts (optional)
/FUZIX/SWAP.IMG       swap space on the card, only if the PSRAM is not used
/FUZIX/RESCUE.IMG     a second filesystem, used if the first is missing or
                      unusable (optional, not yet tested)
/pico2-apps/fuzix.uf2 the kernel, if you use a loader
```

FUZIX writes only inside these files. It can't create them, so to have a log,
make a blank 64 KB file on your computer and copy it to the card:

```console
$ head -c 65536 /dev/zero > LOG.TXT
```

### Updating

Copy the new `fuzix.uf2`, `FUZIX.IMG`, or both over the old ones. **Replacing
`FUZIX.IMG` replaces every file you made in FUZIX**, so keep the old one under
another name if you want anything from it.

Type `shutdown` before you switch off or take the card out. If you forget, the
filesystem inside the image is checked at the next start. The rest of the card
is not affected.

## Using it

`man picocalc` has a summary, and every command has a manual page.

| Key | What it does |
|---|---|
| Ctrl+F1, Ctrl+F2 | change between two screens, each with its own login |
| Shift+Up, Shift+Down | scroll back through the last 200 lines |
| Up, Down, Ctrl-P, Ctrl-N | earlier commands |
| Ctrl-A, Ctrl-E, Ctrl-B, Ctrl-F, Ctrl-K, Ctrl-W, Ctrl-U | edit the line, as in emacs |
| Ctrl-C | stop the program |
| Ctrl-Shift-K | kill the program in front, even if it ignores Ctrl-C |

| Command | What it does |
|---|---|
| `font 32`, `40`, `53`, `64` or `80` | change the number of columns. `/etc/rc` sets 64 at each start: change it there to keep another |
| `sdspeed`, `sdspeed 12` | show or set the speed of the SD card in MHz (starts at 25) |
| `battery` | show how much of the battery is left and used |
| `beep on`, `beep off` | beep for each key, or not. `/etc/rc` has `beep on`. `beep` alone sounds once |
| `vi`, `emacs`, `ed` | editors. `vi` is levee, for files up to 12 KB |
| `top`, `file`, `dmesg`, `clear` | written for this version |
| `loader` | shut down and go to the multi-boot loader's menu |
| `setdate` | set the clock, which stops while the power is off |
| `selftest` | check the commands, library, kernel and disk, and show the disk speed |

There are games in `/usr/games`.

## Limits

- Each program gets 64 KB for its code and data together.
- A program that crashes is stopped, and the rest carries on. There is no memory
  protection though, so a faulty program can still damage others first.
- There is no networking yet, and no job control.

## For developers

The PicoCalc code is in
[`Kernel/platform/platform-rpipico`](Kernel/platform/platform-rpipico), which
has [its own README](Kernel/platform/platform-rpipico/README.md).

- `update-flash.sh` lists what goes into the filesystem. Lines that start with
  `#` and a command are only for the full image made by `mkfatimg.sh`.
- `tests/all.sh` runs every test that does not need a PicoCalc:
  - `tests/run.py`: the FAT32 code, with card images in ordinary files.
  - `tests/qemu/run.sh`: program switching. Needs `qemu-system-arm`.
  - `tests/filesys/run.sh`: the file system code of the kernel, with random
    work on an image, which `fsck` then checks. Needs `gcc -m32`.
  - `tests/screen/run.sh`: the LCD terminal, on a pretend display.
  - `tests/commands.sh`: about 100 checks of the commands, built for the PC.
    Needs a compiler that can do `-m32`.
- `selftest` on the PicoCalc runs the same checks of commands with the real
  library, kernel and card. `selftest crash` tests that a crash stops only one
  program. To add a check, add a line to the tables in
  `utils/selftest.c`.
- After changing a header in `Applications/levee`, delete the `.o` files there.
- To rebuild the kernel from nothing, run
  `make -C Kernel/platform/platform-rpipico clean` first.

## Credits and licence

- [FUZIX](https://github.com/EtchedPixels/FUZIX) is by Alan Cox and its many
  contributors.
- The Raspberry Pi Pico port was started by David Given and carried on by
  Yaroslav Veremenko and others.
- PicoCalc support came from
  [ClockworkPi](https://github.com/clockworkpi/PicoCalc), and was continued by
  Wez Furlong in [wez/FUZIX](https://github.com/wez/FUZIX), which this is based
  on.

The kernel is under the GNU General Public License, version 2. The libraries
are under the LGPL, and each application has its own terms. See
[LICENCE](LICENCE).
