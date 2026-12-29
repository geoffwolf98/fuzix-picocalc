#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <exec.h>
#include "speed.h"
#include "picosdk.h"
#if PICO_RP2350
#include <hardware/structs/trng.h>
#include <hardware/sync.h>
#endif
#include "pico_ioctl.h"
#include <pico/multicore.h>
#include <pico/bootrom.h>
#include <hardware/watchdog.h>
#include <hardware/sync.h>
#include "globals.h"
#include "klog.h"
#include "sysrq.h"
#include "lcdspi.h"
#include "i2ckbd.h"
#include "devfatimg.h"
#include "trace.h"
#ifdef CONFIG_WIFI
#include "wificonf.h"
#include "devnet.h"
#endif

uint8_t sys_cpu = A_ARM;
uint8_t sys_cpu_feat = AF_CORTEX_M0;
uint8_t need_resched;
uaddr_t ramtop = (uaddr_t)(progbase + USERMEM);
uint8_t sys_stubs[sizeof(struct exec)];
uint16_t swap_dev = 0xffff;

/* Unused on this port */

void set_cpu_type(void) {}
void map_init(void) {}
void plt_discard(void) {}
void program_vectors(uint16_t* pageptr) {}

/* Runs with no disk I/O in progress, so it is a safe place to write the log
   and to save the disks */
void plt_idle(void)
{
    klog_flush();
    sysrq_work();
    __wfi();
}

void log_text(const char *p, int max)
{
    while (max-- && *p)
        klog_putc(*p++);
}

void log_num(unsigned n)
{
    if (n > 9)
        log_num(n / 10);
    klog_putc('0' + n % 10);
}

static void log_two(unsigned n)
{
    if (n < 10)
        klog_putc('0');
    log_num(n);
}

/* Seconds since the start */
void log_when(uint32_t s)
{
    log_text(", ", 2);
    log_num(s / 3600);
    klog_putc(':');
    log_two(s / 60 % 60);
    klog_putc(':');
    log_two(s % 60);
    log_text(" after the start", 99);
}

/* Only to the log, and not all the time: who tries again may do so in a loop */
void no_process(void)
{
    static uint32_t last;
    static bool before;
    uint32_t now = time_us_32();
    int used = 0;

    if (before && now - last < 5000000)
        return;
    before = true;
    last = now;
    for (ptptr p = ptab; p < ptab_end; p++)
        used += p->p_status != P_EMPTY;
    log_text(udata.u_error == ENOMEM ? "no memory" : "no process slot", 99);
    log_text(" for a new program: ", 99);
    log_num(used);
    log_text(" of ", 99);
    log_num(maxproc);
    log_text(" slots in use, asked by ", 99);
    log_text(udata.u_ptab->p_name, sizeof(udata.u_ptab->p_name));
    log_text(" (", 99);
    log_num(udata.u_ptab->p_pid);
    log_text(")\n", 99);
}

/* The same for the tables of open files. The one of inodes has a file once */
void no_file(int inodes)
{
    static uint32_t last;
    static bool before;
    uint32_t now = time_us_32();

    if (before && now - last < 5000000)
        return;
    before = true;
    last = now;
    log_text("too many open files: all ", 99);
    log_num(inodes ? ITABSIZE : OFTSIZE);
    log_text(inodes ? " inodes" : " places", 99);
    log_text(" in use, asked by ", 99);
    log_text(udata.u_name, sizeof(udata.u_name));
    log_text(" (", 99);
    log_num(udata.u_ptab->p_pid);
    log_text(")\n", 99);
}

/* pelrun's uf2loader shows its menu if it finds these in the watchdog scratch
   registers, which survive a reboot */
#define LOADER_MAGIC 0xe98cc638u
#define LOADER_MENU 1
static bool reboot_to_loader;
static bool reboot_to_off;

/* The disks are unmounted. The keyboard chip has the power switch. */
static void power_off(void)
{
    lcd_show(1);
    kputs("Switching off.\n");
    klog_flush();
    for (int i=0; i<3; i++)
    {
        /* The timer interrupt uses the same link */
        uint32_t s = save_and_disable_interrupts();
        busy_wait_us(I2C_KBD_GAP);
        int r = i2c_kbd_power_off(1);
        restore_interrupts(s);
        if (r == 0)
            break;
        i2c_kbd_rest();
    }
    busy_wait_ms(5000);
    kputs("Still on: this needs version 1.4 of the keyboard firmware.\n"
        "It is safe to switch off now, with the power button.\n");
    plt_monitor();
}

void plt_reboot(void)
{
    if (reboot_to_off)
        power_off();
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

#ifdef CONFIG_WIFI
static int wifi_on(void)
{
    struct wifi_settings s;
    int err;

    if (esuper())
        return -1;
    err = fatimg_wifi_settings(&s);
    if (wifi_is_given())
        err = ENOMEM;
    if (err == 0 && wifi_start(&s))
        err = EBUSY;
    memset(&s, 0, sizeof(s));
    if (err)
    {
        udata.u_error = err;
        return -1;
    }
    return 0;
}

/* What only the network uses goes to the programs, until the next start. Returns how
   many kB they have then */
static int wifi_give(void)
{
    if (esuper())
        return -1;
    if (wifi_never())
    {
        udata.u_error = EBUSY;
        return -1;
    }
    pagemap_more();
    return procmem;
}

static int ftp_login(char *data)
{
    struct ftp_login f;
    int r;

    if (esuper())
        return -1;
    r = fatimg_ftp_login(&f);
    if (r)
        udata.u_error = r;
    else
        r = uput(&f, data, sizeof(f));
    memset(&f, 0, sizeof(f));
    return r ? -1 : 0;
}

static int wifi_show(char *data)
{
    struct wifi_status s;

    wifi_get_status(&s);
    return uput(&s, data, sizeof(s));
}
#endif

#if PICO_RP2350
/* As the Pico SDK does for its own numbers, which take turns with this: raw
   bits of a free oscillator, without the chip's filters */
static int noise(char *data)
{
    struct noise n;
    spin_lock_t *lock = spin_lock_instance(PICO_SPINLOCK_ID_RAND);
    int bad = 0;

    for (unsigned i = 0; i < 24 && !bad; i += 6)
    {
        uint32_t start = time_us_32();
        uint32_t s = spin_lock_blocking(lock);
        trng_hw->rnd_source_enable = 0;
        trng_hw->sample_cnt1 = 50;
        trng_hw->trng_debug_control = -1u;
        trng_hw->rng_icr = -1u;
        trng_hw->rst_bits_counter = 1;
        trng_hw->rnd_source_enable = 1;
        while (!(trng_hw->trng_valid & 1))
            if (time_us_32() - start > 5000)
            {
                bad = 1;
                break;
            }
        for (unsigned j = 0; j < 6; j++)
            n.word[i + j] = trng_hw->ehr_data[j];
        spin_unlock(lock, s);
        /* Stuck? */
        if (n.word[i] == n.word[i + 1] && n.word[i] == n.word[i + 2])
            bad = 1;
    }
    if (bad)
        udata.u_error = EIO;
    else
        bad = uput(&n, data, sizeof(n));
    memset(&n, 0, sizeof(n));
    return bad ? -1 : 0;
}
#else
static int noise(char *data)
{
    used(data);
    udata.u_error = ENODEV;
    return -1;
}
#endif

#ifdef CONFIG_SD_FATIMG
static int card_sector(char *data)
{
    uint32_t lba;
    uint8_t *buf;
    int r = -1;

    if (esuper() || uget(data, &lba, sizeof(lba)))
        return -1;
    buf = tmpbuf();
    if (!fatimg_card_sector(lba, buf))
        udata.u_error = EIO;
    else
        r = uput(buf, data + offsetof(struct card_sector, data), 512);
    tmpfree(buf);
    return r;
}
#endif

int plt_dev_ioctl(uarg_t request, char *data)
{
    used(data);
    if (request == PICOIOC_FLASH)
    {
        if (esuper())
            return -1;
        reset_usb_boot(0, 0);
        return 0;
    }
    if (request == PICOIOC_LOADER || request == PICOIOC_OFF)
    {
        if (esuper())
            return -1;
        reboot_to_loader = request == PICOIOC_LOADER;
        reboot_to_off = request == PICOIOC_OFF;
        return 0;
    }
    if (request == PICOIOC_NOISE)
        return noise(data);
#ifdef CONFIG_SD_FATIMG
    if (request == PICOIOC_CARD_SECTOR)
        return card_sector(data);
#endif
    if (request == PICOIOC_PROCESS)
        return process_line(data);
    if (request == PICOIOC_SPEED)
        return speed_ioctl((int)data);
    if (request >= PICOIOC_OPEN_LINE && request <= PICOIOC_TRACE_READ)
        return trace_ioctl(request, data);
#ifdef CONFIG_FLASH_PROGRAMS
    if (request == PICOIOC_FLASH_LINE)
        return flashprog_line(data);
    if (request == PICOIOC_FAST)
        return flashprog_fast(data);
#endif
#ifdef CONFIG_WIFI
    if (request == PICOIOC_WAIT)
        return devnet_wait(data);
    if (request == PICOIOC_WIFI_START)
        return wifi_on();
    if (request == PICOIOC_WIFI_STATUS)
        return wifi_show(data);
    if (request == PICOIOC_WIFI_GIVE)
        return wifi_give();
    if (request == PICOIOC_FTP_LOGIN)
        return ftp_login(data);
    if (request == PICOIOC_NET_LINE)
        return devnet_line(data);
#else
    if (request == PICOIOC_WIFI_START || request == PICOIOC_WIFI_STATUS ||
        request == PICOIOC_NET_LINE || request == PICOIOC_FTP_LOGIN ||
        request == PICOIOC_WAIT || request == PICOIOC_WIFI_GIVE)
        udata.u_error = ENODEV;
#endif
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
#ifdef CONFIG_FLASH_PROGRAMS
        /* The constants of a program in the flash */
        usize_t room = is_write ? 0 : flashprog_room((uaddr_t)base);
        if (room)
                return size < room ? size : room;
#endif
#ifdef CONFIG_PROTECT
        /* Below is the kernel's part of it */
        if (base < (const uint8_t *)PROGLOAD ||
#else
        if (!base || base < (const uint8_t *)PROGBASE ||
#endif
            /* Or what is left below comes out as a huge number */
            base >= (const uint8_t *)(size_t)udata.u_ptab->p_top)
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


