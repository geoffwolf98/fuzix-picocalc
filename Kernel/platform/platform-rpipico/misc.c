#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <exec.h>
#include "picosdk.h"
#include "pico_ioctl.h"
#include <pico/multicore.h>
#include <pico/bootrom.h>
#include <hardware/watchdog.h>
#include <hardware/sync.h>
#include "klog.h"
#include "lcdspi.h"

uint8_t sys_cpu = A_ARM;
uint8_t sys_cpu_feat = AF_CORTEX_M0;
uint8_t need_resched;
uaddr_t ramtop = (uaddr_t) PROGTOP;
uint8_t sys_stubs[sizeof(struct exec)];
uint16_t swap_dev = 0xffff;

/* Unused on this port */

void set_cpu_type(void) {}
void map_init(void) {}
void plt_discard(void) {}
void program_vectors(uint16_t* pageptr) {}

/* Runs with no disk I/O in progress, so it is a safe place to write the log */
void plt_idle(void)
{
    klog_flush();
    __wfi();
}

/* pelrun's uf2loader shows its menu if it finds these in the watchdog scratch
   registers, which survive a reboot */
#define LOADER_MAGIC 0xe98cc638u
#define LOADER_MENU 1
static bool reboot_to_loader;

void plt_reboot(void)
{
    klog_flush();
    watchdog_hw->scratch[0] = reboot_to_loader ? LOADER_MAGIC : 0;
    watchdog_hw->scratch[1] = reboot_to_loader ? LOADER_MENU : 0;
    multicore_reset_core1();
    watchdog_reboot(0, 0, 0);
}

void plt_monitor(void)
{
    lcd_show(1); // where the panic message is
    klog_flush(); // save the panic message, if the disk is not busy
    sleep_ms(1); // wait to print any remaining messages
    multicore_reset_core1();
    for(;;) { sleep_until(at_the_end_of_time); }
}

int plt_dev_ioctl(uarg_t request, char *data)
{
    used(data);
    if (request == PICOIOC_FLASH)
    {
        reset_usb_boot(0, 0);
        return 0;
    }
    if (request == PICOIOC_LOADER)
    {
        if (esuper())
            return -1;
        reboot_to_loader = true;
        return 0;
    }
    return -1;
}

uaddr_t pagemap_base(void)
{
    return PROGBASE;
}

usize_t valaddr(const uint8_t *base, usize_t size, uint_fast8_t is_write)
{
        if (base + size < base)
                size = MAXUSIZE - (usize_t)base + 1;
        if (!base || base < (const uint8_t *)PROGBASE)
                size = 0;
        else if (base + size > (const uint8_t *)(size_t)udata.u_ptab->p_top)
                size = (uint8_t *)(size_t)udata.u_ptab->p_top - base;
        if (size == 0)
                udata.u_error = EFAULT;
        return size;
}

usize_t valaddr_r(const uint8_t *pp, usize_t l)
{
	return valaddr(pp, l, 0);
}

usize_t valaddr_w(const uint8_t *pp, usize_t l)
{
	return valaddr(pp, l, 1);
}

/* vim: sw=4 ts=4 et: */


