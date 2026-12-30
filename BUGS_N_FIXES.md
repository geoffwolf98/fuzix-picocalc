# Bugs and fixes

The faults that were found in FUZIX while it was made ready for the PicoCalc, and in
what was added for it. Made from the commits: `git show` with the number in the last
column has the details.

**Where from** says whose fault it was: *FUZIX* was there before this work began,
*ours* came with something added here. Some of the first kind only show on this
computer, as its numbers have 32 bits or as it is fast.

**Fixed in** is the first release with it. 1.11 is not released yet.


## Crashes and hangs of the whole system

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| A broken program stopped the whole system with "fatal exception" (found with tar and long names) | The check of addresses in the Pico port did not refuse one that starts beyond the end of the program. It does now. | FUZIX | 1.10.1 | `e354c633f` |
| Any program that crashed stopped the system | Every fault was a panic. Now only the program ends, with SIGSEGV; a fault in the kernel is still a panic. | FUZIX | 1.0 | `6eb9b09a1` |
| A program in an endless loop could not be stopped | Programs were only switched in system calls. The timer switches them now, and Ctrl+C works. | FUZIX | 1.0 | `87ca4b153` |
| Panic "no free buffers" after 65,536 uses of a buffer | The age of a buffer was worked out wrongly when its 16 bit clock wrapped, where an int has 32 bits. | FUZIX | 1.0 | `9e715dac1` |
| Swap ran out after some 30 processes, and two programs could get the same memory | Swap space was never given back, and a failed request for memory left half of its blocks behind. | FUZIX | 1.0 | `2c1d83693` |
| Sending a full image with the build tool stopped with "no free buffers" | ucp, which runs on the PC, had the same limit of 65,535 blocks. | ours | 1.2 | `78f847736` |
| A call from code in the flash to switchin was a crash | It was not marked as Thumb code. tests/jumps looks for such calls now. (It only showed when more of the kernel moved to the flash.) | FUZIX | 1.5 | `fa698a825` |
| More than 31 swapped programs could end in a panic | Swap on a disk has 31 places. fork() refuses now. | ours | 1.9 | `dcf5eae66` |
| A program that starts itself without end took every place, and nobody could stop it | The last 4 processes and 128 KB of swap are for root. | ours | 1.9 | `b42652347` |

## Damage to files

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| `mv -i` and `cp -i` replaced files without asking when the input was not a keyboard | -i was switched off then. Now nobody to answer means no. | FUZIX | 1.11 | (Toybox tests) |
| Files in use were handed out again ("i_open: bad disk inode") | A copy of sizeof(int) for a 16 bit number ran over the next field, each time the list of free blocks was filled. | FUZIX | 1.0 | `fecf969aa` |
| A new pipe could share its inode with a file | The pipe was not marked as changed. The same commit fixes renaming a file to itself. | FUZIX | 1.0 | `fecf969aa` |
| Files over 137 KB were damaged when emptied and written again, files over 9 KB when shortened | Pointers to blocks that had been freed stayed in the file. | FUZIX | 1.0 | `c49122761` |
| tar stored some files twice | telldir() did not count the places of deleted entries. | FUZIX | 1.0 | `410094e09` |
| fsck always did a full check, and wrote bytes of its memory behind the superblock | It looked for the superblock in the wrong block. | FUZIX | 1.5 | `6f947376b` |
| passwd lost /etc/passwd when /tmp was another disk | The new file was made in /tmp, and rename() does not go from one disk to another. | FUZIX | 1.1 | `acd2c4d56` |
| vi said that all was saved when the disk was full, and had room for only 12 KB | The result of the write was not looked at. The buffer grows with the file now, and a file of which only a part was read is not written over. | FUZIX | 1.5 | `ed5ae9e8c` |
| Damaged data from the SD card was not noticed | The checksum (CRC) was ignored. Commands and blocks are checked and sent again now. | FUZIX | 1.0 | `64377e856` |

## Security

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| read(), stat() and others could write into the memory of another program | Buffers half over the end of a program were copied in full. Copies are all or nothing now, and read() and write() stop at the end. | FUZIX | 1.10.1 | `e354c633f` |
| Every user could read and write every file | open() looked at the permissions only of files that it had just made. | FUZIX | 1.5 | `4c1446317` |
| A program could change the kernel and other programs | There was no memory protection. On the Pico 2 a program reaches only its own memory now. | FUZIX | 1.4 | `401f296c9` |
| A program that used too much stack wrote over its own data | A program says how much it needs, and the processor stops it when it uses more. | FUZIX | 1.8 | `1e42d8b68` |
| picoctl with a wrong word restarted the Pico as a USB drive | It never looked at the word. Since 1.5 it also needs root, and asks. | FUZIX | 1.1 | `d5b094a3b` |

## Kernel, smaller ones

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| kill and killall did not end a program that slept | The loop over the signals left out 15 (SIGTERM) and 31. | FUZIX | 1.3 | `53ef2cb99` |
| kill() found groups that had ended | It also looked at empty places in the process table. | FUZIX | 1.9 | `d57d0f047` |
| A system call that does not exist gave the result of the last one; F_SETFD 0 cleared the flags of other files; F_DUPFD returned 0 | Each put right. | FUZIX | 1.1 | `acd2c4d56` |
| signal() gave back a wrong old handler | Only 16 bits of the address. | FUZIX | 1.5 | `fa698a825` |
| A program could not start with more than 64 KB, and a failed start ended the program that asked | Both put right. Larger ones needed swap in the PSRAM. | FUZIX | 1.1 | `42cb2f5a3` |
| The load was 3.7 with nothing to do | It was measured at the same tick that wakes the programs of the network. | ours | 1.10 | `37604ae4e` |
| pause() and sleep() ended at a signal that nobody catches; access() allowed writing on a read only disk | Both put right. | FUZIX | 1.10 | `7a61996fe` |
| Programs failed with error 23 with a few ssh logins | Too few places for open files. 192 now, the last 12 for root, and dmesg says so. | ours | 1.4 | `83fca707f` |
| Killed programs left a count of waiting programs behind | The code of the network clears it now. | ours | 1.1 | `d7d7fafcb` |
| In /sd the end of long names was missing, and of files that begin the same only the first could be opened | Names were cut after 30 letters. Now the middle is left out. | FUZIX for the PicoCalc | 1.12 | `f9a8a2875` |
| The clock lost time under heavy load, up to 4 minutes in an hour | Each timer tick was set from when the last one had been dealt with, and ticks that came too late were lost. Now they have a fixed schedule, and late ones are made up for. | FUZIX | 1.12 | `972ae6b56` |

## C library

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| The first ssh login on a new image left a busy sshd behind, everything was slow | dirname() looped for ever: a brace in the wrong place. | FUZIX | 1.1 | `2b005bf0e` |
| printf could not print decimal numbers, 0.25 was read as 0.52, cos() was missing | printf called a function that did not exist, strtod() was wrong and is new, and cos.c was not in the build. | FUZIX | 1.0 | `dc0509210` |
| printf of a double could print nonsense | The stack of a new program was not at a multiple of 8. | FUZIX | 1.0 | `e668756e7` |
| sleep() and alarm() were often one second short | r >> 9 where r > 9 was meant. | FUZIX | 1.0 | `3ae199f43` |
| usleep() of less than 0.1 s slept for ever | It was rounded down to 0, which means no limit. | FUZIX | 1.1 | `42cb2f5a3` |
| Wrong answers from isinf, isnan, strchr, memchr, sscanf, fread, fseek and realloc | Each put right, tests/libc checks them. | FUZIX | 1.1 | `2d324178a` |
| printf, scanf, ungetc, ftell, basename and strlcpy were not as the C standard says | Found with libc-test, each put right. | FUZIX | 1.7 | `27d4c3a4a` |
| scanf did nothing with %f, %e and %g | The variant for them was never switched on, and was wrong. | FUZIX | 1.7 | `a1586bf74` |
| Many functions of math.h were declared but not there | They are now. | FUZIX | 1.7 | `a9e68597e` |
| The square root of a negative number ended BASIC, Lua and awk | sqrt() raised a signal. It gives NaN now. | FUZIX | 1.8 | `8072c0e5f` |
| A read of 32,768 bytes looked like an error; Lua lost lines with io.popen() | ssize_t had 16 bits, and fflush(NULL) threw away what was read and not used yet. | FUZIX | 1.8 | `5aa7e2770` |
| utimes() set the wrong time of change | Put right. | FUZIX | 1.5 | `5c8f06f95` |
| strcasestr() found nothing | Its two arguments were the wrong way round. | FUZIX | 1.5 | `be7cee31b` |
| A second name lookup without an answer ended the program with "Alarm clock" | The handler was good for only one signal. | FUZIX | 1.5 | `fa698a825` |
| err() and warn() did not name the program | Nothing set its name. | FUZIX | 1.4 | `0634948bc` |
| The difference of two doubles was one off in the last place, if one was 2^33 times the other | GCC's routine for it, not repaired. The coprocessor of the Pico 2 calculates now, and is right. Found by comparing the two in the soak test, and checked with whole fractions. | GCC | 1.12 | `0746ef978` |

## Shell and commands

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| Programs sometimes had no TERM and other variables, long words were cut | The shell cleared memory that it had used already. | FUZIX | 1.2 | `9b0371362` |
| File names with some characters, and patterns in quotes or with [!...], did not work | Put right. | FUZIX | 1.7 | `573e814af` |
| * wrote behind a folder entry when a name had 30 characters | The end of the name was not marked. | FUZIX | 1.7.1 | `d540a0ef6` |
| du said "Not a directory" and counted too little; -x did nothing on / | One buffer for the names of all levels, since a change for 6502 computers in 2015. And -x took device 0, the root, for none. | FUZIX | 1.10.1 | `fa77296d8` |
| tar failed with names over 100 characters, with archives from a pipe, and with /etc from another directory | It wrote beyond its buffers, and took a short read for an error. | FUZIX | 1.10.1 | `baab773a6` |
| cp, rm, chmod, find and du gave up about 12 folders deep; cp could copy a folder into itself | One open file for each level. They work 50 deep now. | FUZIX | 1.10.1 | `baab773a6` |
| mv could not rename or move a folder | The kernel refused it ("yet", said its source). It changes the folder's .. and the links of both parents now, and refuses to move one into itself. | FUZIX | 1.10.1 | `8f1cb9864` |
| mkdir -p with a path from / crashed | It called itself for / again and again. | FUZIX | 1.7 | `ff84cd4bf` |
| tr a-z did nothing, cut -f1 was refused, uniq printed nothing for a file | Each put right. tr, cut, sort and time were written again later (7566cfa19). | FUZIX | 1.0 | `2d18b1cfb` |
| make looped for ever and never saw the end of a file | Five faults, one of them a char without a sign. | FUZIX | 1.0 | `19ecd2e33` |
| xargs lost names and still said that all was well | It always took 20, also when the line was too long. It counts characters now. | FUZIX | 1.7 | `d145c2d20` |
| rmdir, touch, dd, mount, cowsay, col, xargs and others read or wrote address 0 or beyond a buffer | Found by running every program with only its own memory. | FUZIX | 1.4 | `0634948bc` |
| vi (levee) could loop for ever and write outside its memory | Put right, with cursor keys and screens of any size. | FUZIX | 1.0 | `0d0e58a41` |
| vi: :r put the text above the line, d'a took parts of lines | Put right. | FUZIX | 1.7 | `9902aa0fb` |
| vi ended after two seconds when top had been stopped with Ctrl+C | top left the terminal with its own time limit. All three, top, vi and the shell, put it right now. | ours | 1.5 | `25aacaffc` |
| Programs that read single keys got a time limit of 25 seconds over ssh | 255 in what ssh sends means "no such key", and was taken as a number. | ours | 1.5 | `0f0878d17` |
| The cursor stayed hidden after a game | endwin() shows it again. | FUZIX | 1.10 | `075b51d2d` |
| BBC BASIC did not know the cursor keys of the PicoCalc | It only knew the longer codes that come over ssh. | ours | 1.5 | `adacbaf16` |
| BBC BASIC lost output over ssh after 512 bytes | Reading the keys without waiting also changed the screen, which is the same open file. | ours | 1.5 | `049447290` |
| INT in BBC BASIC was always 0 | Three functions had no declaration in our build. Such a thing stops the build now. | ours | 1.8 | `8072c0e5f` |
| BBC BASIC refused the third MODE after MODE 7 | Each needed 57 KB more. The memory of a picture is kept for the next one. | ours | 1.5 | `6a571fd64` |

## Wi-Fi, ssh and the hardware

| What went wrong | Why, and the fix | Where from | Fixed in | Commit |
|---|---|---|---|---|
| Only one of sshd and ftpd started | The second was told that the Wi-Fi was on already, and took it for an error. | ours | 1.2 | `16bd6c438` |
| ssh stood still and was busy when packets got lost | Each small packet took a large buffer, and select() said that there was room when there was none. | ours | 1.5 | `c71acaa6a` |
| Everything was slow with a few ssh windows | Each sshd ran 20 times a second. Now only when there is something for it. | ours | 1.5 | `cd1f45bd1` |
| Name lookups sometimes hung | connect() of a UDP socket waited for something that never came. | FUZIX | 1.5 | `ba4ba61b0` |
| ssh logins were cut off when several started at once | Room for only two at a time. Four now, and 12 sockets. | ours | 1.7.1 | `7d2475ee4` |
| Commands over ssh and scp failed until a restart, windows still worked | sshd kept pipes open when no process could be started. | ours | 1.7.1 | `6a865fcf5` |
| The keyboard stopped, also after a restart of the Pico | We talk to its chip more slowly, and leave it alone when it does not answer (47dceb23c). The cause is not proven. | FUZIX | 1.0 | `0307c7dff` |
| A pin was driven that selects the Wi-Fi chip | Pin 25 is the LED only on boards without Wi-Fi. | FUZIX | 1.1 | `b97d2912b` |

## Known, not fixed

| What | Remark |
|---|---|
| The keyboard chip can stop answering | See the README. Its firmware 1.6 and later can start the link again after 2.5 seconds, so its makers seem to know the fault. Seen again on 29 Dec 2026 with 1.10.1 and firmware 1.6: nobody typed, no test ran, on battery without a USB cable. Both lines of the link were free, the chip was silent, and it answered again after 4 seconds of quiet. With firmware 1.4 only switching off helped |
| Symbolic links | FUZIX has none. `tar` says so and goes on |

## Found with the tests of Toybox (tests/toybox)

All of these are in 1.11, and all but the ones marked *ours* were in FUZIX before.

| What went wrong | Why, and the fix |
|---|---|
| `grep -e one -e two` only looked for the last one | There was room for one pattern. Up to 32 now |
| `grep` found things in the last line that were not in it | Without a newline at the end the rest of an older, longer line stayed behind it |
| `grep -c` with more than one file, or with -n, printed a name or number for each line | Only one count for each file now, with its name |
| `head -n 5` did not work, only `head -5`, and one missing file ended it | Written again, with -n, -c, -q, -v and `-` |
| `head` in a loop took more of the input than it printed | It goes back to the end of what it printed, if the input is a file |
| `cat` said that all was well when a file was missing or the disk was full | It ends with 1, and stops when it cannot write |
| `wc` did not count the last word without a newline, and took a form feed for a line | Corrected. It knows `-` too, and ends with 1 when a file is missing |
| `tail -n 1` gave two lines when the last had no newline | That is a line too. `tail -` reads the input |
| `echo -ne` printed -ne | The letters can be in one word now. \x41, \a and \e are known |
| `basename /` was empty, `dirname a b` said nothing | Corrected |
| `mkdir -p` could not make folders in its own when umask forbids it to get in | It lets itself into those on the way. -m and -v are new |
| `mv dir/ .` did not work | The / at the end was taken for the end of the name |
| `[ "$x" = y ]` was wrong when x was -e or another option | With one or three words these are never options now |
| `test` ended with 255 after an error, as if killed by a signal | It is 2. -p, -b, -c, -ef and == are new |
| `xargs` ended with 0 when the command was not found, and did not take `-n2` | The usual values 123 to 127. -0, -r and -t are new. Without names the command runs once, as elsewhere |
| `tsort` wrote over its memory with words of 50 letters, and said nothing of a cycle | 255 letters, and it ends with 1 |
| `ln.1` described -s | There are no symbolic links |

`sed`, `grep`, `find` and `diff` were older than POSIX, so in 1.11 they are those of BusyBox.
What went away with the old ones:

| What went wrong | Why, and the fix |
|---|---|
| `sed` crashed with some scripts (`N;2D`), wrote past its room with very long lines, and damaged letters outside of ASCII | BusyBox. `-i`, `-E` and `-s` are new |
| `grep` took `\|`, `+`, `?` and `( )` for special without -E | BusyBox, with a POSIX library for regular expressions. `-r`, `-w`, `-o`, `-A` and more are new |
| `find` without an action printed nothing, `find . -exec ... +` did not work | BusyBox |
| `cat` of a named pipe waited for ever, also when somebody wrote to it | open() slept without looking if the other side was there, and nobody woke it. Now each waits for the other. Found with `diff` |
| Two programs that wrote into one pipe could write over each other's lines | Each kept its own place in the pipe. The pipe itself knows it now |
| A write into a pipe that nobody reads said that all was well | EPIPE and SIGPIPE at once, and not only when the pipe is full |
| `time` showed 0.15 seconds for 3 | The kernel gave the time that has gone by in tenths of a second, and the rest in 1/200 |
| *BusyBox*: `grep -o -e one -e two` used only one of the patterns | One function for each match of each pattern |
| *BusyBox*: `sed -n '$p' - file` took the end of the input for the end of all | It waits until it has all names |
| *BusyBox*: `find -size 1` did not find a small file | Sizes are rounded up to blocks |
| *BusyBox*: ``x=`timeout 9 command` `` always took 9 seconds | The process that watches the time kept the output open. It closes it. Found by the soak test |
| *BusyBox*: `sed l` did nothing, `diff` had no output but -u and no -e, `find` no -ok | Written, `diff` compared with the old one |

## How they were found

- `selftest` on the PicoCalc: the library, the kernel, the disk, memory protection, the
  shell and the commands. It gets a new check for many of the faults above.
- Running every program with only its own memory, comparing with the same commands on
  Linux, libc-test for the library, and the check of damaged disks with fsck.
- Using it.
