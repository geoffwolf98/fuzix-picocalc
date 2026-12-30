#ifndef PICO_IOCTL_H
#define PICO_IOCTL_H

#include <stdint.h>

/* Reboot PI Pico into flash mode */
#define PICOIOC_FLASH 0x0001
/* Make the next reboot stop at the menu of the multi-boot loader */
#define PICOIOC_LOADER 0x0002
#define PICOIOC_OFF 0x0003 /* the next reboot switches off instead */
/* Join the network in config_ftp.conf. ENOENT: no such file, EINVAL: no network
   in it, EBUSY: already on, ENODEV: a kernel without Wi-Fi */
#define PICOIOC_WIFI_START 0x0004
#define PICOIOC_WIFI_STATUS 0x0005 /* fills a struct wifi_status */
/* Only for root: fills a struct ftp_login from config_ftp.conf. Errors as for
   PICOIOC_WIFI_START */
#define PICOIOC_FTP_LOGIN 0x0007
struct ftp_login {
	char user[32];
	char password[64];
};
#define PICOIOC_NET_LINE 0x0006 /* the next socket from index on */
struct net_line {
	uint32_t index;
	uint32_t address, to_address; /* in network order, and the ports */
	uint16_t port, to_port;
	uint8_t kind;		/* 0 TCP, 1 UDP, 2 raw */
	uint8_t state;		/* SS_ in the kernel's netdev.h */
	uint8_t spare[2];
};
/* Wait until one of these can be read (or accepted) or written. Returns how many,
   0 when the time is up */
#define PICOIOC_WAIT 0x0008
struct wait_for {
	uint16_t in, out;	/* a bit for each file, and then those that can */
	int32_t wait;		/* milliseconds, -1 for ever */
};
/* Noise from the chip's generator. It is not even: only for a hash, which needs
   some 1500 bytes to be worth 32. EIO if there is none. */
#define PICOIOC_NOISE 0x0009
struct noise {
	uint32_t word[24];
};
/* The next program that runs from the flash, from index on. ENOENT: no more */
#define PICOIOC_FLASH_LINE 0x000A
struct flash_line {
	uint32_t index;
	char name[16];
	uint32_t code;		/* bytes in the flash */
	uint32_t memory;	/* bytes of memory that it starts with */
	uint32_t starts;	/* how often it ran, up to 65535 */
};
/* Only for root: reads one sector of the SD card itself, not of an image. There
   is no way to write one. EIO: outside the card, or a read error */
#define PICOIOC_CARD_SECTOR 0x000B
struct card_sector {
	uint32_t lba;
	uint8_t data[512];
};
/* These three only for root. The next open file, from index on. ENOENT: no more */
#define PICOIOC_OPEN_LINE 0x000C
struct open_line {
	uint32_t index;
	uint16_t pid, uid;
	char name[8];
	int16_t file;		/* -1 for the directory that it is in */
	uint8_t access;		/* 0 read, 1 write, 2 both */
	uint8_t shared;		/* how many have it as the same open file */
	uint16_t dev, ino, mode, rdev;
	uint32_t size, place;
};
/* Follow what a process does. The caller is the tracer or its child. pid 0: stop */
#define PICOIOC_TRACE_START 0x000D
struct trace_start {
	uint16_t pid, tracer;
	uint32_t follow;	/* its children too */
};
/* Waits, and fills in up to TRACE_MOST. Returns how many, 0 when all have ended */
#define PICOIOC_TRACE_READ 0x000E
#define TRACE_MOST 9
#define TRACE_ENTER 0
#define TRACE_LEAVE 1		/* arg: what it returns, and the error */
#define TRACE_SIGNAL 2		/* arg: which one goes to its handler */
struct trace_record {
	uint16_t pid;
	uint8_t call, kind;
	uint32_t time;		/* microseconds, goes round in 71 minutes */
	uint32_t arg[4];
	uint16_t lost;		/* records before this one */
	uint8_t length;		/* of text: a name, or what is read or written */
	uint8_t text[25];
};
/* The clock of the processor. Returns it in MHz. 0: only that, or 150 or 200 for
   root. EIO: a memory does not work so fast, and it is 150 again */
#define PICOIOC_SPEED 0x000F
/* What the process table does not say of the process pid. Of those of others only root
   gets the arguments. ESRCH: there is none. pid 0 is the kernel */
#define PICOIOC_PROCESS 0x0010
struct process_line {
	uint16_t pid;
	uint16_t data;		/* KB of data and stack, with its code if that was loaded.
				   Of the kernel all of its memory */
	uint8_t length;		/* of text, 0 if they are not known */
	char text[127];		/* the arguments, each ends with a 0. As many as fit */
};
/* Only for root: the memory of the network goes to the programs, until the next start.
   Returns how many kB they have then. EBUSY: Wi-Fi was on already. After it
   PICOIOC_WIFI_START says ENOMEM */
#define PICOIOC_WIFI_GIVE 0x0011
/* Programs that are in the flash can run from memory too: that takes more of it, and is
   faster. 0: the next program that this process starts. Otherwise a struct fast_program:
   ENOENT if it is not in the flash. FAST_ASK returns FAST_OFF or FAST_ON, and only root
   can set them, for each start of it from now on */
#define PICOIOC_FAST 0x0012
#define FAST_OFF 0
#define FAST_ON 1
#define FAST_ASK 2
struct fast_program {
	char name[16];		/* as PICOIOC_FLASH_LINE has it */
	uint32_t what;
};
#define WIFI_OFF 0
#define WIFI_STARTING 1		/* loading the chip's firmware */
#define WIFI_JOINING 2
#define WIFI_NO_ADDRESS 3	/* joined, waiting for DHCP */
#define WIFI_UP 4
#define WIFI_FAILED 5		/* the chip does not answer */
#define WIFI_NOT_FOUND 6	/* no such network */
#define WIFI_BAD_PASSWORD 7
#define WIFI_LOST 8

struct wifi_status {
	uint32_t state;
	uint32_t address;	/* in network order */
	int32_t signal;		/* dBm */
	uint32_t time;		/* seconds since 1970, 0 if not known */
	uint32_t stack_free;	/* bytes of the second core's never used */
	uint32_t netmask, gateway; /* in network order, as are these */
	uint32_t names[2];	/* name servers, 0 if there is none */
	uint8_t mac[6];
	uint8_t given;		/* the programs have its memory */
	uint8_t spare;
};

/* On a tty: change the text size of the LCD to this many columns */
#define PICOIOC_COLUMNS 0x0F40
/* On a tty: the speaker, with one of these */
#define PICOIOC_BEEP 0x0F41
#define BEEP_OFF 0	/* no beep for each key */
#define BEEP_ON 1	/* beep for each key */
#define BEEP_ONCE 2	/* now */
#define BEEP_STATE 3	/* returns BEEP_OFF or BEEP_ON */
#define BEEP_LOW 4	/* now, low and longer */
/* On a tty: the clock of the SD card, 1 to 25 MHz, or one of these */
#define PICOIOC_SDSPEED 0x0F42
#define SDSPEED_GET 0		/* returns MHz */
#define SDSPEED_ERRORS 100	/* returns how many errors were put right */
/* On a tty: the battery */
#define PICOIOC_BATTERY 0x0F43
#define BATTERY_ASK 0		/* ask the keyboard chip, which takes some 50 ms */
#define BATTERY_GET 1		/* returns the charge in %, with BATTERY_CHARGING */
#define BATTERY_CHARGING 128
#define KEYBOARD_ASK 2		/* the same for the version of the chip's firmware */
#define KEYBOARD_GET 3		/* 0x16 is 1.6. 0: older, those do not tell */
/* On a tty: show a picture that the program keeps, in place of the text. With a NULL
 * the text comes back, as it does when anything is written to the screen. The answer
 * is 1 if the other screen is on show: SIGWINCH comes when it is this one again, and
 * then all of it has to be drawn. It is 2 if the display was made black since the last
 * time, as there was text or the other screen: a program on another terminal finds
 * that out with an empty picture, as it gets no signal. The display is 320 by 320,
 * black around the picture */
#define PICOIOC_DRAW 0x0F44
struct lcd_picture {
	uint16_t x, y;		/* where on the display its left top corner is */
	uint16_t w, h;
	uint16_t stride;	/* bytes from one row to the next */
	uint8_t bits;		/* for a pixel: 4 (the left one is high) or 8 */
	uint8_t spare;
	const uint8_t *pixels;
	const uint8_t *palette;	/* 16 or 256 times red, green, blue */
	const uint16_t *rows;	/* for each row the first pixel to draw, and the one
				 * after the last. NULL: all of them */
};
/* On /dev/audio, that plays what is written to it: samples of 16 bits, lowest byte first,
 * left and right. One program at a time can have it open. PICOIOC_PCM_RATE is how many in
 * a second, 8000 to 48000, with PCM_MONO for one channel. At first it is 44100, stereo.
 * It can only be changed when all was played. When it is closed what is left is not
 * played: PCM_DRAIN waits for the end */
#define PICOIOC_PCM_RATE 0x0F46
#define PCM_MONO 0x10000
#define PICOIOC_PCM 0x0F47
#define PCM_DRAIN 0
#define PCM_FLUSH 1		/* forget what is left */
#define PCM_PAUSE 2
#define PCM_GO 3
#define PCM_GAPS 4		/* returns how many times nothing was there in time */
#define PCM_LEFT 5		/* returns how many bytes wait */

/* On a tty: sounds as BBC BASIC has them. Channel 0 is noise, 1 to 3 are tones. Each has
 * a queue for 5 notes: with more than that it is EAGAIN */
#define PICOIOC_SOUND 0x0F45
struct sound {
	uint8_t what;
	uint8_t a[14];
};
#define SOUND_OFF 0
#define SOUND_NOTE 1		/* channel, loudness (0 to -15, or the number of an
				 * envelope), pitch, length in 1/20 s, and these: */
#define SOUND_NOW 1		/* stop what is there */
#define SOUND_HOLD 2		/* only the length counts, the one before can fade out */
#define SOUND_SYNC(n) ((n) << 2) /* start together with n others of the same n */
#define SOUND_ENVELOPE 2	/* the 14 numbers of ENVELOPE */
#define SOUND_ROOM 3		/* channel. Returns how many notes still fit */

#endif
