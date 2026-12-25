#ifndef PICO_IOCTL_H
#define PICO_IOCTL_H

/* Reboot PI Pico into flash mode */
#define PICOIOC_FLASH 0x0001
/* Make the next reboot stop at the menu of the multi-boot loader */
#define PICOIOC_LOADER 0x0002
#define PICOIOC_OFF 0x0003 /* the next reboot switches off instead */
/* On a tty: change the text size of the LCD to this many columns */
#define PICOIOC_COLUMNS 0x0F40
/* On a tty: the speaker, with one of these */
#define PICOIOC_BEEP 0x0F41
#define BEEP_OFF 0	/* no beep for each key */
#define BEEP_ON 1	/* beep for each key */
#define BEEP_ONCE 2	/* now */
#define BEEP_STATE 3	/* returns BEEP_OFF or BEEP_ON */
/* On a tty: the clock of the SD card, 1 to 25 MHz, or one of these */
#define PICOIOC_SDSPEED 0x0F42
#define SDSPEED_GET 0		/* returns MHz */
#define SDSPEED_ERRORS 100	/* returns how many errors were put right */
/* On a tty: the battery */
#define PICOIOC_BATTERY 0x0F43
#define BATTERY_ASK 0		/* ask the keyboard chip, which takes some 50 ms */
#define BATTERY_GET 1		/* returns the charge in %, with BATTERY_CHARGING */
#define BATTERY_CHARGING 128

#endif
