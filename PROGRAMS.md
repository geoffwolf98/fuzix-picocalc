# The programs in FUZIX for the PicoCalc

What is in the disk image, by subject. `man ls` tells more about one of them, and
nearly all have such a page. The commands are in `/bin`, the games in `/usr/games`.
`picoctl programs` shows which of them run from the flash and so take less memory.

## Faster calculations

Large programs such as `python`, `lua` and `bbcbasic` run directly from the flash. That
saves memory, and for most things it is fast enough. For a long calculation, put `fast`
in front:

| Command | What it does |
|---|---|
| `fast bbcbasic saucer.bas` | run it from memory, this one time |
| `fast on lua` | always run `lua` from memory, also after a restart. Only for root |
| `fast off lua` | from the flash again |
| `fast` | what is set, and how much more memory each program would take |

It can be 2 to 4 times as fast, and takes 120 to 200 KB more memory. If there is not
enough, the program runs from the flash as usual.

`python`, `lua`, `awk`, `bbcbasic` and C programs with `double` calculate on the double
coprocessor of the Pico 2, without any setting. C programs compiled earlier have to be
compiled again for that.

## Files and folders

| Command | What it does |
|---|---|
| `fm` | file manager with two panes: copy, move, delete, look, change |
| `ls` | list the files in a folder |
| `ll` | list files with all details, as `ls -l` |
| `cp` | copy files |
| `mv` | move or rename files |
| `rm` | remove files |
| `mkdir` | make a folder |
| `rmdir` | remove an empty folder |
| `ln` | give a file another name |
| `touch` | set the time of a file to now, or make an empty one |
| `chmod` | change who may read, write or run a file |
| `chown`, `chgrp` | change the owner or the group of files |
| `find` | look for files. From BusyBox |
| `tree` | show folders and what is in them as a tree |
| `file` | say what kind of file something is |
| `stat` | show everything the disk knows about a file |
| `which` | find where a command is |
| `pwd` | show the folder you are in |
| `basename`, `dirname` | the last part of a path, or the rest of it |
| `readlink`, `realpath` | the full path of a file |
| `mktemp` | make a temporary file with a new name |
| `truncate` | make a file shorter or longer |
| `mkfifo`, `mknod` | make a pipe with a name, or a device file |
| `du` | space used by folders |
| `df` | free space on the disks |
| `sync` | write everything to the card |

## Looking at text

| Command | What it does |
|---|---|
| `cat` | show or join files |
| `less` | look through text, forwards and backwards |
| `more`, `pg` | show text a screen at a time |
| `head`, `tail` | the first or the last lines |
| `grep`, `egrep`, `fgrep` | find lines that match a pattern, or that have a fixed text. From BusyBox |
| `wc` | count lines, words and characters |
| `strings` | find the text in a program |
| `hexdump`, `hd`, `xxd`, `od` | show the bytes of a file |
| `look` | find words in a sorted list |
| `diff`, `diff3` | show how two or three files differ. `diff` is from BusyBox |
| `diffh` | the same for very large files |
| `cmp` | say if two files are the same, and where they differ |
| `comm` | compare two sorted lists |

## Editors

| Command | What it does |
|---|---|
| `vi`, `levee` | full screen editor. `vi` is levee |
| `emacs`, `fleamacs` | very small editor with the keys of Emacs. It is fleamacs, not the real one |
| `vile` | an even smaller `vi` |
| `ed` | line editor |

## Changing text

| Command | What it does |
|---|---|
| `sort` | sort lines |
| `uniq` | remove repeated lines |
| `cut`, `paste` | take columns out of lines, or put them together |
| `tr` | change characters into others |
| `sed` | edit text as it goes past, or a file in its place. From BusyBox |
| `awk` | find lines and work with their fields. From BusyBox |
| `join` | join two lists on a common field |
| `split` | split a file into pieces |
| `fold` | break long lines |
| `expand`, `unexpand` | change tabs into spaces, or back |
| `nl` | number the lines |
| `tac` | show the lines last one first |
| `rev` | turn every line round |
| `shuf` | mix the lines |
| `dos2unix`, `unix2dos` | change the line ends of Windows, or back |
| `patch` | put the changes that `diff` found into a file |
| `pr` | divide text into pages for printing |
| `col`, `deroff` | take printer codes, or nroff codes, out of text |
| `ptx` | make an index of the words |
| `tsort` | put things in order when some must come before others |
| `tee` | copy what goes past into a file |
| `printf`, `echo` | print text |
| `seq` | count |
| `yes` | repeat y for ever |

## Packing and checking

| Command | What it does |
|---|---|
| `tar` | many files in one |
| `gzip`, `gunzip`, `zcat` | make files smaller, and as they were |
| `decomp16` | unpack an old `.Z` file |
| `uue`, `uud` | turn a file into plain text, and back |
| `md5sum`, `sha256sum` | checksums, the same as on other computers |
| `sum`, `cksum` | older checksums |
| `crypt`, `makekey` | very old encryption. Not safe today |

## Languages

| Command | What it does |
|---|---|
| `cc` | C compiler, with library and headers |
| `make` | build what is out of date |
| `python` | MicroPython 1.29. `fast python` for long calculations, as for the next two |
| `lua` | Lua 5.4 |
| `eigenmath` | mathematics with letters: derivatives, integrals, equations, matrices. `draw(sin(x))` draws functions, curves and surfaces, also over SSH |
| `teletext` | teletext pages from the internet, as on a television: Ceefax with the news of today, Teefax, Oracle and more than 70 others |
| `bbcbasic` | BBC BASIC with graphics and sound, also over SSH. `*VI` edits the program in `vi` |
| `fforth` | Forth |
| `m4` | macro processor |
| `bc`, `dc` | calculate with as many digits as you like |
| `expr`, `test`, `[` | work out a sum, or compare, in a script |
| `size` | how big the parts of a program are |
| `strace` | show what a program asks of the system |
| `units` | convert between units |
| `factor` | prime factors of numbers |

## Shells

| Command | What it does |
|---|---|
| `fsh` | the shell you log in to, with line editing, history and Tab |
| `sh` | the plain shell, for scripts |
| `sash` | a very small one, for emergencies |
| `env`, `printenv` | show the environment, or run something with another one |
| `xargs` | run a command with arguments from the input |
| `time` | how long a command takes |
| `timeout` | stop a command after a time |
| `nice` | run a command with a lower priority |
| `nohup` | let a command go on after you log out |
| `watch` | run a command again and again |
| `sleep` | wait |
| `at`, `atrun` | run a command later |
| `cron` | run commands at set times |
| `true`, `false` | do nothing, successfully or not |

## What is running

| Command | What it does |
|---|---|
| `top` | what is running, busiest first |
| `ps` | list the programs that run |
| `kill`, `killall` | stop a program by number, or by name |
| `free` | memory in use |
| `uptime` | how long the system has been running |
| `lsof`, `fuser` | which programs have which files open |
| `dmesg` | messages of the kernel |
| `uname` | name and version of the system |
| `pagesize` | print the page size |
| `ac`, `accton` | keep account of logins and of programs |

## The PicoCalc itself

| Command | What it does |
|---|---|
| `font` | change the text size |
| `battery` | how full the battery is |
| `lowbat` | warn when the battery is low, and switch off in time |
| `play` | music: MP3 and WAV files, also over SSH |
| `beep` | make a sound, or beep for each key |
| `picokeys` | list the special keys |
| `picoctl` | versions, the programs in flash, or restart as a USB drive |
| `speed` | speed of the processor |
| `fast` | run a program from memory instead of the flash, see [above](#faster-calculations) |
| `sdspeed` | speed of the SD card |
| `cardcheck` | look for damage on the SD card. It only reads |
| `gpiotool` | set and read pins |
| `clear`, `cls` | clear the screen |
| `reset`, `tset` | put the screen and keys right again |
| `selftest` | check that everything works |
| `bench` | measure how fast the system is |
| `memhog` | take all the memory there is, as a test |
| `off` | switch off |
| `loader` | go to the menu of the loader |
| `shutdown`, `halt`, `reboot` | stop or restart |

## Network

| Command | What it does |
|---|---|
| `wifi` | join the network, set the clock, and choose if Wi-Fi goes on at each start or its memory is for programs |
| `wget`, `curl` | get files and pages from the web, also `https://` |
| `htget` | older and simpler: `htget url file`, only `http://` |
| `ssh` | log in to another computer |
| `sshd` | let others log in |
| `scp` | copy files to and from another computer |
| `sftp-server` | the part of `sshd` that moves files |
| `ftpd` | let others copy files with FTP |
| `nc` | connect to a port, or wait at one |
| `telnet` | connect to a port and type. Nothing is encrypted |
| `ping` | see if a computer answers. Ctrl-C stops it |
| `netstat` | the network connections |
| `ifconfig`, `ipconfig` | the address and other settings |
| `cu` | talk to a serial port |

## Users

| Command | What it does |
|---|---|
| `passwd` | change a password |
| `adduser`, `addgroup`, `deluser`, `delgroup` | add and remove users and groups |
| `su` | be another user for a while |
| `newgrp` | change to another group |
| `id`, `groups` | who you are, and your groups |
| `whoami`, `logname` | your user name |
| `who` | who is logged in |
| `write`, `wall` | send a message to a user, or to everybody |
| `mesg` | allow such messages, or not |

## Date and time

| Command | What it does |
|---|---|
| `date` | show the date and time |
| `setdate` | set the clock |
| `cal` | calendar |
| `calendar` | reminders for today |
| `almanac` | what happened on this day |

## Disks and the system

| Command | What it does |
|---|---|
| `mount`, `umount`, `remount` | add, take away or change a filesystem |
| `mkfs` | make a new filesystem. It wipes what was there |
| `fsck`, `fsck-fuzix` | check a filesystem. Not on the one that is in use |
| `labelfs` | give a filesystem a name |
| `fdisk` | divide a disk into partitions |
| `swapon` | use a device for swapping |
| `dd` | copy a file or a device block by block |
| `bd` | show a block of a device |
| `blkdiscard` | tell a device to forget its contents |
| `dosread` | read a file from a DOS disk |
| `setboot` | write the start options of a disk |
| `prtroot` | name of the disk that the system runs from |
| `chmem` | change how much memory a program asks for |
| `stty`, `tty` | settings and name of the terminal |
| `tget` | what the terminal can do |
| `telinit` | change the run level |
| `border`, `mode`, `kbdrate` | for other computers with FUZIX. Of no use on the PicoCalc |
| `substroot` | helps the scripts that start the system |
| `busybox` | the one program behind many of the small commands. `man busybox` lists them |

## Help

| Command | What it does |
|---|---|
| `man` | the manual: `man ls` |
| `manscan`, `marksman` | tools for writing manual pages |
| `banner` | write large letters |

## Games

| Game | What it is |
|---|---|
| `frotz` | text adventures by Infocom, and newer ones, from the folder `Stories` on the SD card. Bring your own |
| `advent` | the original cave adventure |
| `adv01` to `adv14b`, `myst01` to `myst11` | 26 text adventures by Scott Adams and Brian Howarth |
| `startrek` | save the Federation |
| `invaders` | they come from space |
| `backgammon` | the board game |
| `hamurabi` | rule ancient Sumeria |
| `dopewars` | a trading game |
| `fish` | Go Fish, the card game |
| `wump` | hunt the Wumpus |
| `ttt` | noughts and crosses in three dimensions |
| `moo` | find the number |
| `arithmetic` | practise sums |
| `fortune` | a saying |
| `cowsay` | a talking cow |
| `z1`, `z2`, `z3`, `z4`, `z5`, `z8` | older players for the same stories as `frotz` |
| `qrun`, `advint` | play games made with the Quill, or with AdvSys |
