#ifndef KLOG_H
#define KLOG_H

/*
 *	Kernel message log: the last KLOG_SIZE bytes of kernel output, readable
 *	through /dev/klog (see utils/dmesg.c), and copied to /FUZIX/LOG.TXT on
 *	image cards that have one.
 */

#define KLOG_SIZE	4096		/* must be a power of 2 */
#define KLOG_MINOR	128		/* of the system device */

/* LOG.TXT is divided into slots, one for each boot, oldest reused first */
#define KLOG_SLOT	32		/* sectors */

extern void klog_putc(uint8_t c);
extern int klog_sys_read(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag);
extern int klog_sys_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag);

/* Start logging to a file of this many sectors */
extern void klog_start(uint32_t sectors);
/* Write out anything new. Only from places that cannot interrupt disk I/O. */
extern void klog_flush(void);

/* Only to the log: up to max characters of a text */
extern void log_text(const char *p, int max);
extern void log_num(unsigned n);
extern void log_when(uint32_t seconds);	/* ", 0:05:12 after the start" */

/* Provided by devfatimg.c. Return true on success. */
extern bool fatimg_log_io(uint32_t sector, uint8_t *buf, bool is_read);

#endif
