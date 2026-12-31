# FUZIX on the PicoCalc

[FUZIX](https://github.com/EtchedPixels/FUZIX) is a small Unix. This version
runs on a [ClockworkPi PicoCalc](https://github.com/clockworkpi/PicoCalc) with
a standard Raspberry Pi Pico 2 W, using the PicoCalc's own screen, keyboard and
SD card slot.

**The SD card stays an ordinary FAT32 card.** FUZIX lives in one file on it,
`/FUZIX/FUZIX.IMG`. There is nothing to partition, nothing to write to a raw
device, and your other files and programs stay where they are.

> [!WARNING]
> **This could corrupt your SD card. Back up the whole card first, or use a
> spare one.**
> This is experimental software. FUZIX writes directly to the card's sectors.
> It is meant to write only inside its own files, but a bug, a bad connection
> or losing power could damage other files on the card, or the whole card. You
> use it at your own risk.
>
> Always type `off` when you have finished. It shuts everything down cleanly and
> switches the PicoCalc off too. (With keyboard firmware older than 1.4 it says
> when it is safe to use the power button.) If you use a multi-boot loader, as
> most people will, type `loader` to shut down and go straight to its menu, ready
> to pick another program.
> Do one of these before you switch off or take the card out.
>
> **Updating?** A new `FUZIX.IMG` replaces every file you made in FUZIX.
> Rename the old one to `FUZIX.OLD` first.

## How this differs from the main FUZIX

**The disk is an ordinary file on the SD card, so the card doesn't need repartitioning.**

| | Main FUZIX, Raspberry Pi Pico version | This version |
|---|---|---|
| Where FUZIX's disk lives | In the Pico's flash memory, or in its own partition on the SD card | In one normal file, `/FUZIX/FUZIX.IMG`, on a FAT32 card |
| Setting up a card | Partition it on a computer, then write the image to the partition with `dd` | Copy the file on, like any other |
| The rest of the card | Shares the card only if you make room by partitioning | Your other files and programs stay where they are |
| Backing up or updating | Read or write the raw partition | Copy the file |
| Swap | A second partition, turned on by hand | The PicoCalc's PSRAM, with no setup |
| Sharing the processor | Cooperative: a program keeps the processor until it makes a system call | Programs are forced to take turns, so one that uses all the processor time and never makes a system call should not hang the system |

It also uses the PicoCalc's own screen, keyboard, battery reading and SD card slot, where the main version uses a serial or USB console. The PicoCalc support builds on [Wez Furlong's version](https://github.com/wez/FUZIX).

## What you need

- A PicoCalc with a Raspberry Pi Pico 2 W. No other board has been tested.
- An SD card formatted as FAT32, with about 35 MB free.
- The ready made files from the
  [releases page](https://github.com/geoffwolf98/fuzix-picocalc/releases), or a
  Linux computer to build them.

- If the keys ever stop working while the rest goes on: the keyboard chip in
  the PicoCalc has firmware of its own, and from version 1.6 it can put this
  right by itself. `picoctl version` shows which one you have. The
  [maker's instructions](https://github.com/clockworkpi/PicoCalc/wiki/Setting-Up-Arduino-Development-for-PicoCalc-keyboard)
  tell how to update it. The switch for it is inside the case, where the screen
  can come loose: tape it down first.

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

That kernel has no Wi-Fi. For the one in the releases, which has it:

```console
$ cmake -S . -B build-wifi -DPICO_BOARD=pico2_w -DWIFI=ON -DTOTALMEM=392
$ make -C build-wifi
$ make flashprogs BUILD=build-wifi
$ ./mkfatimg.sh
```

The kernel is then `build-wifi/fuzix-flash.uf2`. It has 48 common programs with it,
which run from the Pico's flash memory and so leave more memory free. It belongs to the
`FUZIX.IMG` made after it: with another one those programs run from the card instead.
`picoctl programs` lists them.

`TOTALMEM` is how much memory the programs get, in KB. Options for the `cmake` line:

| Option | What it does |
|---|---|
| `-DWIFI=ON` | Wi-Fi, for the Pico 2 W. Without it there is no network at all, and `-DTOTALMEM=436` fits. With it, `wifi disable` gives programs 432 KB without a new kernel |
| `-DSCROLLBACK=ON -DTOTALMEM=364` | Shift+Up and Shift+Down scroll back through the last 200 lines of each screen. That takes 25 KB, so the programs get 364 KB and not 392 |

To change an option later, run the `cmake` line again with the new one (`OFF` takes it
out), then the lines after it.

The first build downloads the Raspberry Pi Pico SDK and the Wi-Fi driver. The last step makes the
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
/FUZIX/RESCUE.IMG     a small read only filesystem, used if the first is
                      missing or unusable. Made by mkrescue.sh (optional,
                      not yet tested on a PicoCalc)
/pico2-apps/fuzix.uf2 the kernel, if you use a loader
```

FUZIX writes only inside these files. It can't create them, so to have a log,
make a blank 64 KB file on your computer and copy it to the card:

```console
$ head -c 65536 /dev/zero > LOG.TXT
```

FUZIX checks its own files at each start, and says so if two of them share space on
the card, or if the card was not removed cleanly from a computer the last time. If
your card may have errors, check it on the computer first (`chkdsk` on Windows): a file
that shares space with `FUZIX.IMG` would be damaged, and damage FUZIX. `cardcheck`
looks for that on the PicoCalc. If a faulty program writes over what FUZIX knows about
the card, then FUZIX stops instead of writing in the wrong place.

### Updating

Copy the new `fuzix.uf2`, `FUZIX.IMG`, or both over the old ones. **Replacing
`FUZIX.IMG` replaces every file you made in FUZIX**, so keep the old one under
another name if you want anything from it.

Type `off` to shut down and switch the PicoCalc off, `loader` to shut down and
go to the multi-boot loader's menu, or `shutdown` to shut down and leave the power
on. Do this before you take the card out. If you forget, the
filesystem inside the image is checked at the next start. The rest of the card
is not affected.

## Using it

**[PROGRAMS.md](PROGRAMS.md) lists all the commands and games**, by subject. `man picocalc`
has a summary, and nearly every command has a manual page.

| Key | What it does |
|---|---|
| Ctrl+F1, Ctrl+F2 | change between two screens, each with its own login |
| Shift+Up, Shift+Down | page up and down in `less`, `vi` and `emacs` |
| Up, Down, Ctrl-P, Ctrl-N | earlier commands |
| Ctrl-R | search the earlier commands: type a part of one, Ctrl-R again for an older one |
| Ctrl-A, Ctrl-E, Ctrl-B, Ctrl-F, Ctrl-K, Ctrl-W, Ctrl-U | edit the line, as in emacs |
| Ctrl-C | stop the program |

Emergency keys, for when something is stuck. F6 to F10 are Shift with F1 to F5. Hold
them for a second; a short press does nothing.

| Key | What it does |
|---|---|
| Ctrl+F6 | kill the program in front, even if it ignores Ctrl-C |
| Ctrl+F7 | show what FUZIX is doing |
| Ctrl+F8 | save everything to the card |
| Ctrl+F10, then Y | save and restart. The next start checks the disk, so normally type `reboot` |
| Ctrl+F10 for 5 seconds | restart at once, without saving |

The screens do not scroll back: that memory is for programs. Use `less` for long output,
as in `ls -l /bin | less`. A kernel with scroll back can be built, see below.

If the screen says `FUZIX HAS STOPPED`, a photo of it shows where the kernel was.

| Command | What it does |
|---|---|
| `font 32`, `40`, `53`, `64` or `80` | change the number of columns. `/etc/rc` sets 64 at each start: change it there to keep another |
| `speed`, `speed 200` | show the speed of the processor, or set it to 150 or 200 MHz. It starts at 150 |
| `fast bbcbasic saucer.bas` | run a program from memory instead of the flash. It takes more memory, and what calculates a lot is 2 to 4 times as fast. `fast on bbcbasic`: always |
| `sdspeed`, `sdspeed 12` | show or set the speed of the SD card in MHz (starts at 25) |
| `picokeys` | list the special keys |
| `memhog` | take all the memory, to test that FUZIX survives it |
| `battery` | show how much of the battery is left and used |
| `lowbat` | started by `/etc/rc`: a low beep at 20%, messages at 10%, and a clean shutdown at 5%, unless it is charging. Change the levels there |
| `ls /sd`, `cp /sd/notes.txt .` | the SD card itself, with the files you put on it on a computer. Only for reading, and only for root: `man sd` |
| `cardcheck` | look for damage on the SD card. It only reads |
| `play` | play music from MP3 and WAV files: `play /sd/*.mp3` |
| `beep on`, `beep off` | beep for each key, or not. `/etc/rc` has `beep on`. `beep` alone sounds once |
| `vi`, `emacs`, `ed` | editors. `vi` is levee, for files up to 12 KB |
| `top`, `file`, `dmesg`, `clear`, `reset`, `tset` | written for this version |
| `loader` | shut down and go to the multi-boot loader's menu |
| `off` | shut down and switch the PicoCalc off |
| `watch` | run a command every two seconds: `watch free` |
| `strace ls` | show what a program asks of the system, as it does so. `-f` with the programs it starts, `-c` only counts, `-p 23` one that runs already |
| `lsof`, `fuser file` | who has which files open, and who has this one |
| `md5sum`, `sha256sum` | checksums, to see if a copy is good. `-c` checks a list of them |
| `wget`, `curl` | get files and pages from the web, `http://` and `https://`. `man wget`, `man curl` |
| `setdate` | set the clock, which stops while the power is off |
| `selftest` | check the commands, library, kernel and disk, and show the disk speed |

### Programming

| Command | What it does |
|---|---|
| `cc hello.c -o hello` | a C compiler, with the headers and library of FUZIX. `man cc` says what it does not know. For curses add `-lcurses -ltermcap` |
| `python` | MicroPython 1.29 |
| `lua` | Lua 5.4 |
| `eigenmath` | mathematics with letters and exact fractions: `d(sin(x)^2,x)`, `inv(((1,2),(3,4)))`. `draw(sin(x))` shows it, `draw(sin(x) cos(y))` is a surface |
| `teletext` | teletext as on a television: `teletext ceefax` has the news of today, `p` lists the pages, F1 to F4 are the coloured keys. More than 70 services, also from other countries |
| `bbcbasic` | BBC BASIC, with graphics and sound on the PicoCalc, also when you type over SSH (pictures then only as root) |

### Network

Put a file `config_ftp.conf` in the root of the SD card (`man wifi` says what goes
in it). FUZIX then joins your Wi-Fi at each start and sets the clock.

| Command | What it does |
|---|---|
| `wifi` | show the network, its strength and the address |
| `wifi disable` | no Wi-Fi: programs get its 40 KB, so 432 KB and not 392. `wifi enable` and a restart bring it back |
| `wifi optional` | Wi-Fi and `sshd` stay off after a start, until you type `wifi on` |
| `ssh user@address` | log in to another computer |
| `sshd` | let others log in: `ssh root@address` from a computer. Set a password with `passwd` first, without one it lets nobody in |
| `ftpd` | copy files to and from FUZIX with any FTP program. Off until you type it |
| `netstat` | show the connections |

`/etc/rc.wifi` starts `sshd` once there is a network. It lets nobody in until you have typed
`passwd`. `ftpd` is off: type `ftpd` when you need it, or take away the `#` in front of its
line in `/etc/rc.wifi`. Its login is `ftp_user` and `ftp_password` from `config_ftp.conf`.
Whoever has them can change every file and so take over FUZIX, and FTP is not encrypted. If a
loader made that file, the login may be as simple as `user` and `user`: set a good password
there, then `rm /etc/ftpd.conf`. `scp` and `sftp` do the same job, encrypted. Both servers are
meant for your home network: do not open them to the internet. The PicoCalc's own screens log
in as root without a password. See `/etc/inittab` to change that.

Tab completes the names of commands and files: press it twice to see the choices. Log in as `top` to see what is running. There are games in `/usr/games`.

`frotz` plays text adventures: Zork and the others by Infocom, and the many newer ones
for the same Z-machine. Put the stories in a folder `Stories` on the SD card. `frotz` lists
them, and `frotz zork1` plays one. No stories come with it.

## Limits

- A program can use up to 388 KB when swap is in the PSRAM. With swap on a disk it is
  64 KB. It gets 4 KB of stack if it does not ask for more: `cc -z stack-size=16384`.
- A program that crashes is stopped, and the rest carries on: it can reach only its
  own memory, and read the flash. The screen then says what it did, for example
  `not its memory: 0x0`. A program that uses more stack than it has is stopped as well.
  One can still go wrong inside its own memory.
- The network is new. FUZIX can not connect to its own address.
- Up to 64 programs can run at once, with 192 open files between them. An SSH login takes
  3 or 4 programs.
- There is no job control.

## For developers

The PicoCalc code is in
[`Kernel/platform/platform-rpipico`](Kernel/platform/platform-rpipico), which
has [its own README](Kernel/platform/platform-rpipico/README.md).

- `update-flash.sh` lists what goes into the filesystem. Lines that start with
  `#` and a command are only for the full image made by `mkfatimg.sh`.
- `tests/all.sh` runs every test that does not need a PicoCalc:
  - `tests/run.py`: the FAT32 code, with card images in ordinary files.
  - `tests/qemu/run.sh`: memory protection and program switching. Needs
    `qemu-system-arm`.
  - `tests/arm/run.py`: the real programs, each with only its own memory.
  - `tests/filesys/run.sh`: the file system code of the kernel, with random
    work on an image, which `fsck` then checks. Needs `gcc -m32`.
  - `tests/screen/run.sh`: the LCD terminal, on a pretend display.
  - `tests/commands.sh`: about 100 checks of the commands, built for the PC.
    Needs a compiler that can do `-m32`.
- `selftest` on the PicoCalc runs the same checks of commands with the real
  library, kernel and card. `selftest protect` tries to get at the memory of the
  kernel and of other programs, and `selftest crash` tests that a crash stops only
  one program. To add a check, add a line to the tables in
  `utils/selftest.c`.
- `RELEASE` is the version. The kernel shows it with `uname -v`, the image has it in
  `/etc/release`, and `/etc/rc` warns when the two are not the same.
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

- Wi-Fi in the kernel is the [driver of the CYW43439](https://github.com/georgerobotics/cyw43-driver)
  by George Robotics, version 2.0.0, MIT licence, with
  [lwIP](https://savannah.nongnu.org/projects/lwip/) by Adam Dunkels and others, BSD
  licence. USB is [TinyUSB](https://github.com/hathach/tinyusb) by Ha Thach, MIT licence.
  Their licences are in the zip of each release.
- `ssh` and `sshd` are [Dropbear](https://matt.ucc.asn.au/dropbear/dropbear.html)
  by Matt Johnston and others, with LibTomCrypt and LibTomMath by Tom St Denis and
  others. See [its licence](Applications/ssh/LICENSE).
- `awk`, `nohup` and everything in `busybox` (`man busybox`), with `grep`, `sed`, `find`
  and `diff`, are from [BusyBox](https://busybox.net) by Erik Andersen, Denys Vlasenko and
  others, GNU General Public License 2.
- The regular expressions of the C library (`regex.h`) are
  [TRE](https://github.com/laurikari/tre) by Ville Laurikari, and it has them and `fnmatch()`
  from [musl](https://musl.libc.org) by Rich Felker and others. Their licences are in
  `Library/libs/re_comp.c` and `Library/libs/fnmatch.c`.
- Calculating with doubles on the coprocessor of the Pico 2 is from the
  [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk). See
  `Library/libs/dcp_armm0.inc`.
- `bbcbasic` is [BBC BASIC](https://github.com/rtrussell/BBCSDL) by R. T. Russell. See
  [its licence](Applications/bbcbasic/LICENSE).
- `frotz` is [Frotz](https://gitlab.com/DavidGriffith/frotz) by Stefan Jokisch, David
  Griffith and others, GNU General Public License 2 or later. See
  [its licence](Applications/frotz/COPYING).
- `play` has the MP3 decoder [libmad](https://www.underbit.com/products/mad/) by Underbit
  Technologies, GNU General Public License 2 or later. See
  [its licence](Applications/play/mad/COPYING).
- `teletext` has the letters of [Bedstead](https://github.com/textmodes/bedstead) by Ben
  Harris, Simon Tatham and Marnanel Thurman, public domain (CC0). How pages are drawn was
  checked against [vbit-iv](https://github.com/peterkvt80/vbit-iv) by Peter Kwan, MIT licence.
  The pages are not part of FUZIX: they come from those who make them, such as
  [NMS Ceefax](https://nmsceefax.co.uk), [Teefax](https://github.com/teletexx/service-teefax)
  and the others in `Applications/teletext/teletext.c`, and belong to them.
- `eigenmath` is [Eigenmath](https://github.com/georgeweigt/eigenmath) by George Weigt,
  BSD 2-Clause License, at the start of its source. `draw()` is our own.
- `lua` is [Lua](https://www.lua.org) by PUC-Rio. See
  [its licence](Applications/lua/LICENSE).
- `python` is [MicroPython](https://github.com/micropython/micropython) by Damien P.
  George and others. See [its licence](Applications/micropython/LICENSE) and
  [what is in it](Applications/micropython/README).
- `wget` and `curl` are our own, with [BearSSL](https://www.bearssl.org) by Thomas
  Pornin for https and the list of certificates from Mozilla. See
  [what is in it](Applications/web/README.md) and
  [its licence](Applications/web/bearssl/LICENSE.txt).
- `cc` is the [Fuzix Compiler Kit](https://github.com/EtchedPixels/Fuzix-Compiler-Kit)
  by Alan Cox and contributors, with new code for this processor, and the
  preprocessor of dev86 by Bruce Evans, Robert de Bath and others. See
  [what is in it](Applications/cc/README.md) and its licences,
  [GPL 3](Applications/cc/src/COPYING) and [GPL 2](Applications/cc/cpp/COPYING).

The kernel is under the GNU General Public License, version 2. The libraries
are under the LGPL, and each application has its own terms. See
[LICENCE](LICENCE).
