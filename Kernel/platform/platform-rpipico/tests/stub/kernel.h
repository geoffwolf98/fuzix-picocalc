/* Just enough of the kernel to build blkdev.c and devfatimg.c on the host */
#ifndef STUB_KERNEL_H
#define STUB_KERNEL_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>

#define CONFIG_SD_FATIMG
#define CONFIG_TRIM
#define FATIMG_DEFAULT_ROOT 2
#define MAX_BLKDEV 4
#define BLKSIZE 512
#define BLKSHIFT 9
#define BLKFLSBUF 1
#define HDIO_TRIM 2
#define BLKGETSIZE 3
#define used(x) ((void)(x))
#define __packed __attribute__((packed))
typedef uintptr_t uarg_t;

struct stub_udata {
	uint8_t *u_dptr;
	uint16_t u_nblock;
	uint16_t u_block;
	int u_error;
	uint8_t *u_base;
	uint32_t u_offset, u_count;
};
extern struct stub_udata udata;
typedef int irqflags_t;
#define di() 0
#define irqrestore(x) ((void)(x))
#define d_blkoff(shift) 0

int uput(const void *from, void *to, size_t n);
int uget(const void *from, void *to, size_t n);
uint16_t umove(uint16_t n);
uint16_t ugetw(const void *p);
void panic(const char *why);
void *tmpbuf(void);
void tmpfree(void *p);
#endif
