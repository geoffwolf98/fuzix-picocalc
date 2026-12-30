#ifndef CONFIG_H
#define CONFIG_H
#include "tusb_config.h"
/*
 * Set this according to your SD card pins
 *  CONFIG_RC2040
 *      SCK GPIO 14
 *      TX  GPIO 15
 *      RX  GPIO 12
 *      CS  GPIO 13
 *  CONFIG_MAKER_PI
 *	    SCK GPIO 10
 *	    TX  GPIO 11
 *	    RX  GPIO 12
 *	    CS  GPIO 15
 *  CONFIG_PICOCALC
 *	    SCK GPIO 18
 *	    TX  GPIO 19
 *	    RX  GPIO 16
 *	    CS  GPIO 17
 *  If Undefined
 *      SCK GPIO 2
 *      TX  GPIO 3
 *      RX  GPIO 4
 *      CS  GPIO 5
 */

//#define CONFIG_RC2040
#define CONFIG_PICOCALC
/* We have a GPIO interface */
#define CONFIG_DEV_GPIO
/* Enable to make ^Z dump the inode table for debug */
#undef CONFIG_IDUMP
/* Enable to make ^A drop back into the monitor */
#undef CONFIG_MONITOR
/* Enable to support network stack */
#ifdef CONFIG_WIFI
#define CONFIG_NET
#define NSOCKET 12	/* NET_SOCKETS in netcore.h. At most 16: bits in devnet.c */
#else
#undef CONFIG_NET
#endif
#undef CONFIG_NET_NATIVE
/* Profil syscall support (not yet complete) */
#undef CONFIG_PROFIL
/* Multiple processes in memory at once */
#define CONFIG_MULTI
/* 32bit with flat memory */
#undef CONFIG_FLAT
/* Pure swap */
#define CONFIG_BANKS 1
/* brk() calls pagemap_realloc() to get more memory. */
#define CONFIG_BRK_CALLS_REALLOC
/* Inlined irq handling */
#define CONFIG_INLINE_IRQ
/* Trim disk blocks when no longer used */
#define CONFIG_TRIM
/* Enable single tasking */
#define CONFIG_SWAP_ONLY
#define CONFIG_SPLIT_UDATA
/* Enable SD card code. */
#define CONFIG_SD
#define SD_DRIVE_COUNT 1
/* Check all that goes to and from the card, see devsdspi.c */
#define CONFIG_SD_CRC
/* Enable dynamic swap. */
#define CONFIG_PLATFORM_SWAPCTL
/* Platform manages process brk. */
#define CONFIG_PLATFORM_BRK
/* Platform IOCTL on /dev/sys (maj:min)(4:6) */
#define CONFIG_DEV_PLATFORM

#define CONFIG_32BIT
#define CONFIG_USERMEM_DIRECT
/* Serial TTY, no VT or font */
#undef CONFIG_VT
#undef CONFIG_FONT8X8

/* Built in NAND flash. Warning, it's unstable. */
//#define CONFIG_PICO_FLASH

/* A program can only use its own memory, see protect.c */
#if PICO_RP2350
#define CONFIG_PROTECT
#endif

/* Programs with their code in the flash, behind the kernel: flash.mk */
#if !PICO_RP2040
#define CONFIG_FLASH_PROGRAMS
#endif

/* time() of type 2: microseconds since the start */
#define CONFIG_TIME_US
#define plt_time_us(t) do { uint64_t us = time_us_64(); (t)->low = us; (t)->high = us >> 32; } while (0)
extern unsigned long long time_us_64(void);

/* A program can be first in line, and the last to be swapped out: see pcm.c */
#define CONFIG_FIRST_PROC

/* Program layout */

#define UDATA_BLKS  3
#define UDATA_SIZE  (UDATA_BLKS << BLKSHIFT)

#if TOTALMEM == 0
#error TOTALMEM should have been defined via cmake
#endif
#define NETMEM 0

#ifdef CONFIG_NET_NATIVE
#undef NETMEM
#define NETMEM 10
#endif

#define USERMEM ((TOTALMEM-NETMEM)*1024)

#define PROGSIZE (65536 - UDATA_SIZE)
extern uint8_t progbase[USERMEM];
#define udata (*(struct u_data*)progbase)

#define USERSTACK (4*1024) /* 4kB, if a program does not say what it needs */
#define u_stacklow u_codebase /* the stack may not go below this, see protect.c */

#define CONFIG_CUSTOM_VALADDR
#define PROGBASE ((uaddr_t)&progbase[0])
#define PROGLOAD ((uaddr_t)&progbase[UDATA_SIZE])
/* PROGSIZE is what a program can have when swap is a disk. In the PSRAM there is
 * room for more, see most_blocks() in swapper.c, so this is all of the memory. */
/* It can become more, see pagemap_more() in swapper.c */
#define PROGTOP ramtop
#define SWAPBASE PROGBASE
#define SWAPTOP (PROGBASE + (uaddr_t)alignup(udata.u_break - PROGBASE, 1<<BLKSHIFT)) /* never swap in/out data above break */
#define SWAP_SIZE   ((PROGSIZE >> BLKSHIFT) + UDATA_BLKS)
#define MAX_SWAPS   (2048*2 / SWAP_SIZE) /* for a 2MB swap partition */

#define BOOT_TTY (512 + 1)   /* Set this to default device for stdio, stderr */
                          /* In this case, the default is the first TTY device */

/* Each takes 96 bytes. The room to swap them to is shared, see swapper.c */
#if !PICO_RP2040
#define PTABSIZE 64	/* top.c has room for as many */
#define CONFIG_ROOT_PROCS 4	/* the last ones, and some swap space, are only for root */
#endif

/* The usual 10 for a program, 15 for everything and 20 inodes are too few for ssh next
   to a few shells and ftpd. A program can not have more than 16 (u_cloexec) */
#define UFTSIZE 16
#define OFTSIZE 192	/* 12 bytes each. An ssh login keeps about 9, a shell script 2 */
#define CONFIG_ROOT_FILES 12	/* the last ones are only for root */
#define ITABSIZE 88	/* 80 bytes each. An ssh login keeps about 5 */
/* Say so in the log when one of these is full, see misc.c */
#define CONFIG_REPORT_FILES
extern void no_file(int inodes);
#define TICKSPERSEC 200   /* Ticks per second */
/* 
 * Boot cmd line.
 * [BOOTDEVICE] [tty=<TTYLIST>]
 * 
 * <BOOTDEVICE> - use `hda` for built-in flash or `hdbX` for SD card, where X is partition number
 * <TTYLIST> - list of TTY devices in order. If not specified system will
 *      map USB devices to tty1-4 and UART0 to tty5 if USB is connected. Or UART0 to tty1 etc if not.
 *      Example: `tty=usb1,uart1,usb2`
*/
#define CMDLINE	NULL	  /* Location of root dev name */

#define BOOTDEVICENAMES "hd#"
#define SWAPDEV    (swap_dev) /* dynamic swap */

/* Device parameters */
#define NUM_DEV_TTY_UART 1 /* min 1 max 2*/
#define DEV_UART_0_TX_PIN PICO_DEFAULT_UART_TX_PIN
#define DEV_UART_0_RX_PIN PICO_DEFAULT_UART_RX_PIN
#define DEV_UART_1_TX_PIN 6
#define DEV_UART_1_RX_PIN 7
#define DEV_UART_1_CTS_PIN 8
#define DEV_UART_1_RTS_PIN 9
#define NUM_DEV_TTY_USB 4 /* min 1 max 4. */
#if PICO_RP2040
#define NUM_DEV_TTY_LCD 1
#else
#define NUM_DEV_TTY_LCD 2 /* virtual screens, max 5. 3kB each, 16kB with SCROLLBACK */
#endif
#ifdef CONFIG_WIFI
#define NUM_DEV_TTY_PTY 4 /* for who logs in over the network, devpty.c. The last ones */
#else
#define NUM_DEV_TTY_PTY 0
#endif
#define NUM_DEV_TTY (NUM_DEV_TTY_UART + NUM_DEV_TTY_USB + NUM_DEV_TTY_LCD + NUM_DEV_TTY_PTY)
#define DEV_USB_DETECT_TIMEOUT 5000 /* (ms) Total timeout time to detect USB host connection*/
#define DEV_USB_INIT_TIMEOUT 2000 /* (ms) Total timeout to try not swallow messages */

#define TTYDEV   BOOT_TTY /* Device used by kernel for messages, panics */
#define NBUFS    20       /* Number of block buffers */
#define NMOUNTS	 4	  /* Number of mounts at a time */

#define MAX_BLKDEV	4

#define CONFIG_SMALL

#define plt_copyright() /* */
/* A program could not start another one: for dmesg, see misc.c */
extern void no_process(void);
#define plt_no_process() no_process()
#define swap_map(x) ((uint8_t*)(x))

/* Prevent name clashes wish the Pico SDK */
#define BOOTDEVICENAMES "hd#"

/* Look for /FUZIX/FUZIX.IMG on a FAT32 SD card, and use it as the root
   filesystem. Without one, fall back to partitions. See devfatimg.c */
#define CONFIG_SD_FATIMG
#define CONFIG_FATFS		/* the card itself, read only, see devfatfs.c */
/* Root in partition mode: the SD card is hda (CONFIG_PICO_FLASH is off), so
   this is hda2 */
#define FATIMG_DEFAULT_ROOT 2

#ifdef CONFIG_SD_FATIMG
extern uint16_t fatimg_root_dev;
#define BOOTDEVICE fatimg_root_dev
#else
#define BOOTDEVICE FATIMG_DEFAULT_ROOT
#endif

#define MANGLED 1
#include "mangle.h"

#define DEBUG

#endif
// vim: sw=4 ts=4 et

