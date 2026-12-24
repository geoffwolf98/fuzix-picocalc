#ifndef PICO_IOCTL_H
#define PICO_IOCTL_H

/* Reboot PI Pico into flash mode */
#define PICOIOC_FLASH 0x0001
/* Make the next reboot stop at the menu of the multi-boot loader */
#define PICOIOC_LOADER 0x0002
/* On a tty: change the text size of the LCD to this many columns */
#define PICOIOC_COLUMNS 0x0F40

#endif
