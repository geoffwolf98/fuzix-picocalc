#include <kernel.h>
#include <version.h>
#include <kdata.h>
#include <devsys.h>
#include <blkdev.h>
#include <tty.h>
#include <devtty.h>
#include <dev/devsd.h>
#include <printf.h>
#include "globals.h"
#include "picosdk.h"
#include <hardware/irq.h>
#include <hardware/structs/timer.h>
#include <pico/multicore.h>
#include "core1.h"
#include "klog.h"
#include "preempt.h"
#include "sysrq.h"
#include "devnet.h"
#include "devpty.h"
#include "pcm.h"
#include "splash.h"

extern void add_argument(const char *s);	/* start.c */

struct devsw dev_tab[] =  /* The device driver switch table */
{
// minor    open         close        read      write           ioctl
// ---------------------------------------------------------------------
  /* 0: /dev/hd - block device interface */
  {  blkdev_open,   no_close,   blkdev_read,    blkdev_write,	blkdev_ioctl},
  /* 1: /dev/fd - Floppy disk block devices */
  {  no_open,	    no_close,	no_rdwr,	no_rdwr,	no_ioctl},
  /* 2: /dev/tty	TTY devices */
  {  tty_open,     tty_close,   tty_read,  tty_write,  plt_tty_ioctl },
  /* 3: /dev/lpr	Printer devices */
  {  no_open,     no_close,   no_rdwr,   no_rdwr,  no_ioctl  },
  /* 4: /dev/mem etc	System devices (one offs) */
  {  pcm_open,     pcm_close,    klog_sys_read, pcm_write, pcm_ioctl  },
  /* Pack to 7 with nxio if adding private devices and start at 8 */
#if NUM_DEV_TTY_PTY
  {  no_open,      no_close,   no_rdwr,   no_rdwr,  no_ioctl  },
  {  no_open,      no_close,   no_rdwr,   no_rdwr,  no_ioctl  },
  {  no_open,      no_close,   no_rdwr,   no_rdwr,  no_ioctl  },
  /* 8: /dev/pty: the other end of the last ttys */
  {  ptm_open,     ptm_close,  ptm_read,  ptm_write,  ptm_ioctl  },
#endif
};

/* When the next tick is due */
static uint64_t due;
#define TICK_US		(1000000 / TICKSPERSEC)

bool validdev(uint16_t dev)
{
    /* This is a bit uglier than needed but the right hand side is
       a constant this way */
    if(dev > ((sizeof(dev_tab)/sizeof(struct devsw)) << 8) - 1)
	return false;
    else
        return true;
}

static void timer_tick_cb(unsigned alarm)
{
    irqflags_t irq = di();
    udata.u_ininterrupt = 1;

    absolute_time_t next;
    uint64_t now = time_us_64();
    sysrq_count();

    tty_interrupt();
    sysrq_tick();
#ifdef CONFIG_WIFI
    devnet_tick();
#endif

    /* Each tick is due 5 ms after the one before, however late that came, and those
       that could not come while the interrupts were off are made up for: the clock
       counts them. After a very long stop only the last 10 seconds. */
    if (now > due + 10000000)
        due = now - 10000000;
    do {
        while (due <= now) {
            timer_interrupt();
            due += TICK_US;
        }
        update_us_since_boot(&next, due);
        now = due;
    } while (hardware_alarm_set_target(0, next));

    udata.u_ininterrupt = 0;
    preempt_tick();
    irqrestore(irq);
}

#ifdef CONFIG_NET
extern void netdev_init(void);
#endif

#ifdef CONFIG_PICOCALC
/* Some of the kernel runs from the flash, see ld/. How fast that is depends on
 * how the loader left it. */
static void flash_speed(void)
{
    /* Past the cache */
    const volatile uint32_t *p = (const volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE;
    uint32_t t = time_us_32();
    for (int i = 0; i < 4096; i++)
        p[i];
    t = time_us_32() - t;
    kprintf("flash: %d KB/s\n", (int)(16000000 / (t + 1)));
}
#endif

void device_init(void)
{
#ifdef CONFIG_PICOCALC
    /* F2 at the start, see splash.c */
    if (splash_no_rc)
        add_argument("norc");
#endif
    /* Timer interrup must be initialized before blcok devices.
       set_boot_line uses pause syscall which will not be operational otherwise. */
    preempt_init();
#ifdef CONFIG_PROTECT
    protect_init();
#endif
    sysrq_init();
    hardware_alarm_claim(0);
    due = time_us_64();
    hardware_alarm_set_callback(0, timer_tick_cb);
    hardware_alarm_force_irq(0);

    /* The flash device is too small to be useful, and a corrupt flash will
     * cause a crash on startup... oddly. */
#ifdef CONFIG_PICO_FLASH
    flash_dev_init();
#endif
#ifdef CONFIG_NET
	netdev_init();
#endif
    sd_rawinit();
    devsd_init();
#ifdef CONFIG_PICOCALC
    flash_speed();
    psram_swap_init();
#ifdef CONFIG_FLASH_PROGRAMS
    flashprog_init();
#endif
#endif
}

/* vim: sw=4 ts=4 et: */
