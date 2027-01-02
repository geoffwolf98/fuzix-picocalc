#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdbool.h>
#include <vt.h>
#include <tty.h>
#include "rawuart.h"
#include "picosdk.h"
#include <pico/multicore.h>
#include "core1.h"
#include "devtty.h"
#include "lcdspi.h"
#include "i2ckbd.h"
#include "preempt.h"
#include "beep.h"
#include "sdspeed.h"
#include "pico_ioctl.h"
#include "i2ckbd.h"
#include "klog.h"
#include "devpty.h"
#include "splash.h"

uint8_t ttybuf[TTYSIZ * NUM_DEV_TTY];

int ttymap_count;
struct ttymap ttymap[NUM_DEV_TTY + 1];
struct s_queue ttyinq[NUM_DEV_TTY + 1];
tcflag_t termios_mask[NUM_DEV_TTY + 1];

void no_setup(uint_fast8_t minor, uint_fast8_t devn, uint_fast8_t flags)
{
    used(minor);
    used(devn);
    used(flags);
}

struct ttydriver ttydrivers[] =
{
    { rawuart_putc,     rawuart_ready,      rawuart_sleeping,       rawuart_getc,       rawuart_setup },
    { usbconsole_putc,  usbconsole_ready,   usbconsole_sleeping,    usbconsole_getc,    no_setup },
    {lcd_putc,lcd_ready,lcd_sleeping,lcd_getc,no_setup},
#if NUM_DEV_TTY_PTY
    { pty_putc,         pty_ready,          pty_sleeping,           pty_getc,           no_setup },
#endif
};

static void devtty_defconfig(uint8_t drv, int count, int minor)
{
    int devnum = 1;
    while (devnum <= count)
    {
        ttymap[minor].tty = devnum++;
        ttymap[minor].drv = drv;
        if (drv == TTYDRV_USB)
        {
            termios_mask[minor] = _CSYS;
        }
        else
        {
            termios_mask[minor] = CSIZE | CBAUD | PARENB | PARODD | _CSYS;
        }
        minor++;
    }
}

/* To be called right after startup to be able to print boot messages */
void devtty_early_init(void)
{
    init_i2c_kbd();
    lcd_init();// init spi lcd
    lcd_clear();
    splash_show();
    rawuart_early_init();
    core1_init();
    splash_wait();
    devtty_init();
}

void devtty_init(void)
{
    int defconfig = 0;
    if (ttymap_count == 0)
    {
        defconfig = 1;
    }
    for (int i = 1; i <= NUM_DEV_TTY; i++)
    {
        ttyinq[i].q_base = ttyinq[i].q_head = ttyinq[i].q_tail = &ttybuf[TTYSIZ * (i - 1)];
        ttyinq[i].q_size = TTYSIZ;
        ttyinq[i].q_count = 0;
        ttyinq[i].q_wakeup = TTYSIZ / 2;
    }

    if (defconfig)
    {
        int usb_detected = 0;
#ifdef CONFIG_USB_CONSOLE
        absolute_time_t detect = delayed_by_ms(get_absolute_time(), DEV_USB_DETECT_TIMEOUT);

        while (absolute_time_diff_us(get_absolute_time(), detect) > 0)
        {
            if (usbconsole_is_available(1))
            {
                usb_detected = 1;
                break;
            }
        }
#endif

        if (usb_detected)
        {
            devtty_defconfig(TTYDRV_USB, NUM_DEV_TTY_USB, 1);
            devtty_defconfig(TTYDRV_UART, NUM_DEV_TTY_UART, 1 + NUM_DEV_TTY_USB);
            devtty_defconfig(TTYDRV_LCD, NUM_DEV_TTY_LCD, 2 + NUM_DEV_TTY_USB);
            absolute_time_t until = delayed_by_ms(get_absolute_time(), DEV_USB_INIT_TIMEOUT);
            while (absolute_time_diff_us(get_absolute_time(), until) > 0)
            {
                tight_loop_contents();
            }
            kprintf("devtty: %s as default tty\n", "usb");
        }
        else
        {
            devtty_defconfig(TTYDRV_UART, NUM_DEV_TTY_UART, 1 + NUM_DEV_TTY_LCD);
            devtty_defconfig(TTYDRV_LCD, NUM_DEV_TTY_LCD, 1);
            devtty_defconfig(TTYDRV_UART, NUM_DEV_TTY_USB, 1 + NUM_DEV_TTY_LCD + NUM_DEV_TTY_UART);
            kprintf("devtty: %s as default tty\n", "lcd");
        }
        ttymap_count = NUM_DEV_TTY;
    }
#if NUM_DEV_TTY_PTY
    devtty_defconfig(TTYDRV_PTY, NUM_DEV_TTY_PTY, PTY_FIRST);
#endif
}

/* Output for the system console (kprintf etc) */
void kputchar(uint_fast8_t c)
{
    klog_putc(c);
    /* If tty's were not properly initialized */
    if (ttymap_count == 0)
    {
        if (c == '\n')
            rawuart_putc(1, '\r');
        rawuart_putc(1, c);
    }
    else
    {
        if (c == '\n')
        {
            while (tty_writeready(1) != TTY_READY_NOW)
            {
                tight_loop_contents();
            }
            tty_putc(1, '\r');
        }
        while (tty_writeready(1) != TTY_READY_NOW)
        {
            tight_loop_contents();
        }
        tty_putc(1, c);
    }
}

void tty_putc(uint_fast8_t minor, uint_fast8_t c)
{
    struct ttymap *map = &ttymap[minor];
    if (map->tty == 0)
        return;
    struct ttydriver *drv = &ttydrivers[map->drv];
    drv->putc(map->tty, c);
}

ttyready_t tty_writeready(uint_fast8_t minor)
{
    struct ttymap *map = &ttymap[minor];
    if (map->tty == 0)
        return TTY_READY_LATER;
    struct ttydriver *drv = &ttydrivers[map->drv];
    return drv->ready(map->tty);
}

/* The screen with a picture is on show again */
void tty_picture(uint8_t devn)
{
    for (uint_fast8_t m = 1; m <= NUM_DEV_TTY; m++)
        if (ttymap[m].tty == devn && ttymap[m].drv == TTYDRV_LCD)
            sgrpsig(ttydata[m].pgrp, SIGWINCH);
}

static int draw_ioctl(uint_fast8_t lcd, const uint8_t *data)
{
    struct lcd_picture p;
    usize_t row;

    if (!data)
        return lcd_draw(lcd, NULL);
    if (valaddr_r(data, sizeof(p)) != sizeof(p))
        return -1;
    memcpy(&p, data, sizeof(p));
    row = p.bits == 4 ? (p.w + 1) / 2 : p.w;
    if ((p.bits != 4 && p.bits != 8) || !p.w || !p.h || p.x + p.w > 320 || p.y + p.h > 320
        || p.stride < row || p.stride > 4096 || ((size_t)p.rows & 1))
    {
        udata.u_error = EINVAL;
        return -1;
    }
    row += (p.h - 1) * p.stride;
    if (valaddr_r(p.pixels, row) != row || valaddr_r(p.palette, 3 << p.bits) != 3 << p.bits
        || (p.rows && valaddr_r((const uint8_t *)p.rows, 4 * p.h) != 4 * p.h))
    {
        udata.u_error = EFAULT;
        return -1;
    }
    return lcd_draw(lcd, &p);
}

/* Tell getty and the editors about the size of the LCD */
int plt_tty_ioctl(uint_fast8_t minor, uarg_t request, char *data)
{
    uint_fast8_t m = minor ? minor : udata.u_ptab->p_tty;
#ifdef CONFIG_PICOCALC
    /* Also for who is there over the network */
    if (request == PICOIOC_BEEP)
        return beep_ioctl((int)data);
    if (request == PICOIOC_SOUND)
        return sound_ioctl((const uint8_t *)data);
    if (request == PICOIOC_BATTERY)
    {
        int r = 0;
        if ((int)data == BATTERY_ASK)
            i2c_kbd_ask_battery();
        else if ((int)data == KEYBOARD_ASK)
            i2c_kbd_ask_version();
        else if ((int)data == KEYBOARD_GET)
        {
            if ((r = i2c_kbd_version()) == -1)
                udata.u_error = EAGAIN;
        }
        else if ((r = i2c_kbd_battery()) == -1)
            udata.u_error = EAGAIN;
        return r;
    }
#endif
    if (m && m <= NUM_DEV_TTY && ttymap[m].tty && ttymap[m].drv == TTYDRV_LCD)
    {
        if (request == VTSIZE)
            return lcd_text_size(ttymap[m].tty);
        if (request == PICOIOC_DRAW)
            return draw_ioctl(ttymap[m].tty, (const uint8_t *)data);
        if (request == PICOIOC_SDSPEED)
            return sdspeed_ioctl((int)data);
        if (request == PICOIOC_COLUMNS)
        {
            struct tty *t = &ttydata[m];
            if (lcd_set_columns(ttymap[m].tty, (int)data))
            {
                udata.u_error = EINVAL;
                return -1;
            }
            t->winsize.ws_row = lcd_text_size(ttymap[m].tty) >> 8;
            t->winsize.ws_col = lcd_text_size(ttymap[m].tty) & 0xFF;
            sgrpsig(t->pgrp, SIGWINCH);
            return 0;
        }
    }
    return tty_ioctl(minor, request, data);
}

/* For the moment */
int tty_carrier(uint_fast8_t minor)
{
    return 1;
}

void tty_sleeping(uint_fast8_t minor)
{
    struct ttymap *map = &ttymap[minor];
    if (map->tty == 0)
        return;
    struct ttydriver *drv = &ttydrivers[map->drv];
    drv->sleeping(map->tty);
}

void tty_data_consumed(uint_fast8_t minor) {}

/*
 *	This function is called whenever the terminal interface is opened
 *	or the settings changed. It is responsible for making the requested
 *	changes to the port if possible. Strictly speaking it should write
 *	back anything that cannot be implemented to the state it selected.
 */
void tty_setup(uint_fast8_t minor, uint_fast8_t flags)
{
    struct ttymap *map = &ttymap[minor];
    if (map->tty == 0)
        return;
    struct ttydriver *drv = &ttydrivers[map->drv];
    drv->setup(minor, map->tty, flags);
}

void tty_interrupt(void)
{
    int c;
    beep_tick();
    for (int minor = 1; minor <= ttymap_count; minor++)
    {
        struct ttymap *map = &ttymap[minor];
        if (map->tty == 0)
            continue;
        struct ttydriver *drv = &ttydrivers[map->drv];
        while ((c = drv->getc(map->tty)) >= 0)
        {
            if (tty_inproc(minor, c) == 0)
            {
                break;
            }
        }
        if (map->drv == TTYDRV_LCD && map->tty == lcd_shown() && i2c_kbd_kill)
        {
            i2c_kbd_kill = 0;
            kill_foreground(minor);
        }
    }
}
/* vim: sw=4 ts=4 et: */
