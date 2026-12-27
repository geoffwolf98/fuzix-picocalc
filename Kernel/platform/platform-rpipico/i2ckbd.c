#include <stdio.h>
#include <pico/stdio.h>
#include "i2ckbd.h"
#include "klog.h"
#include "sysrq.h"

static uint8_t i2c_inited = 0;
static uint8_t keycheck = 0;
static uint8_t failures = 0;
uint8_t i2c_kbd_shift = 0;
uint8_t i2c_kbd_ctrl = 0;
uint8_t i2c_kbd_alt = 0;
volatile uint8_t i2c_kbd_kill = 0; // the emergency key for it, see sysrq.c

// The battery is asked for on the same link, between two questions for a key.
// keycheck: what was asked, 0 nothing, 1 a key, 2 the battery, 3 the version
#define REG_VERSION 0x01
#define REG_KEY 0x09
#define REG_BATTERY 0x0B
static volatile uint8_t battery_wanted = 0;
static volatile int16_t battery_reply = -1;

void i2c_kbd_ask_battery(void) {
    battery_reply = -1;
    battery_wanted = 1;
}

// The version of its firmware: 0x16 is 1.6, 0 an older one, -1 no answer yet
static volatile uint8_t version_wanted = 0;
static volatile int16_t version_reply = -1;

void i2c_kbd_ask_version(void) {
    version_reply = -1;
    version_wanted = 1;
}

int i2c_kbd_version(void) {
    return version_reply;
}

// The charge in %, and 128 more while charging. -1 if there is no answer yet
int i2c_kbd_battery(void) {
    return battery_reply;
}

// Cut the power after some seconds. Only for keyboard firmware 1.4 or later. Not
// while the timer interrupt can use the link. 0 if the chip took it.
#define REG_OFF 0x0E
#define REG_WRITE 0x80
int i2c_kbd_power_off(uint8_t seconds) {
    uint8_t msg[2] = { REG_OFF | REG_WRITE, seconds };
    return i2c_write_timeout_us(I2C_KBD_MOD, I2C_KBD_ADDR, msg, 2, false, 50000) == 2 ? 0 : -1;
}

// These run in the timer interrupt, so no printf and no long waits
#define I2C_KBD_TIMEOUT 10000 // us

void init_i2c_kbd(){
    gpio_set_function(I2C_KBD_SCL, GPIO_FUNC_I2C);
    gpio_set_function(I2C_KBD_SDA, GPIO_FUNC_I2C);
    i2c_init(I2C_KBD_MOD, I2C_KBD_SPEED);
    gpio_pull_up(I2C_KBD_SCL);
    gpio_pull_up(I2C_KBD_SDA);

    i2c_inited = 1;
    keycheck = 0;
}
// After a failed transfer the two ends can disagree about where they are, with the keyboard
// holding the data line low for ever. Clock it until it lets go, then start again.
static void recover_i2c_kbd(void) {
    i2c_deinit(I2C_KBD_MOD);
    gpio_init(I2C_KBD_SDA);
    gpio_init(I2C_KBD_SCL);
    gpio_pull_up(I2C_KBD_SDA);
    gpio_pull_up(I2C_KBD_SCL);
    for (int i = 0; i < 9 && !gpio_get(I2C_KBD_SDA); i++) {
        gpio_set_dir(I2C_KBD_SCL, GPIO_OUT); // low
        busy_wait_us(5);
        gpio_set_dir(I2C_KBD_SCL, GPIO_IN);  // high
        busy_wait_us(5);
    }
    init_i2c_kbd();
}

// Only to the log, as this is in the timer interrupt. The first few will do.
static void kbd_log(const char *what, uint16_t reply) {
    static uint8_t lines = 0;
    if (lines >= 30)
        return;
    lines++;
    for (const char *p = "keyboard: "; *p; p++) klog_putc(*p);
    while (*what) klog_putc(*what++);
    for (int i = 12; i >= 0; i -= 4) klog_putc("0123456789ABCDEF"[(reply >> i) & 15]);
    log_when(time_us_64() / 1000000);
    klog_putc('\n');
}

// The keyboard chip starts its side of the link again when nobody has reached it for
// 2.5 s (ResetI2CBus() in its firmware). That can fail if there is traffic just then, so
// after some resets of our side leave it alone for longer than that, again and again.
#define KBD_QUIET 4000000 // us
static uint8_t resets = 0, quiet = 0, lost = 0;
static uint32_t quiet_since;

static void be_quiet(void) {
    resets = 0;
    quiet = lost = 1;
    quiet_since = time_us_32();
}

// Try the question again after a failure, and reset the bus if it keeps failing
static int kbd_failed(void) {
    keycheck = 0;
    sysrq_let_go();
    if (++failures >= 4) {
        failures = 0;
        kbd_log("no answer, bus reset, lines ", gpio_get(I2C_KBD_SDA) | gpio_get(I2C_KBD_SCL) << 4);
        recover_i2c_kbd();
        if (++resets >= 3)
            be_quiet();
    }
    return -1;
}

static void kbd_answered(void) {
    failures = resets = keycheck = 0;
    if (lost) {
        lost = 0;
        for (const char *p = "keyboard: answers again"; *p; p++) klog_putc(*p);
        log_when(time_us_64() / 1000000);
        klog_putc('\n');
    }
}

// It did not take the order to switch off: give it the time to start its link again
void i2c_kbd_rest(void) {
    be_quiet();
    busy_wait_us(KBD_QUIET - 200000);
}

static int write_i2c_kbd(uint8_t reg){
    int retval;
    unsigned char msg[2];
    msg[0] = reg;

    if(i2c_inited == 0) return -1;

    retval = i2c_write_timeout_us(I2C_KBD_MOD, I2C_KBD_ADDR, msg, 1, false, I2C_KBD_TIMEOUT);
    if ( retval == PICO_ERROR_GENERIC || retval == PICO_ERROR_TIMEOUT) {
        return -1;
    }
    return 0;
}

int read_i2c_kbd(){
    static uint32_t last = 0;
    int retval;
    uint16_t buff = 0;
    int c  = -1;

    if(i2c_inited == 0) return -1;
    if (quiet) {
        if (time_us_32() - quiet_since < KBD_QUIET) return -1;
        quiet = 0;
    }
    if (time_us_32() - last < I2C_KBD_GAP) return -1;
    last = time_us_32();

    if(keycheck == 0){
        // Ask now and collect the answer on the next poll. There is no key yet:
        // returning 0 here would hand programs in raw mode a stream of NULs.
        uint8_t ask = battery_wanted ? 2 : version_wanted ? 3 : 1;
        if (write_i2c_kbd(ask == 2 ? REG_BATTERY : ask == 3 ? REG_VERSION : REG_KEY) < 0)
            return kbd_failed();
        if (ask == 2) battery_wanted = 0;
        if (ask == 3) version_wanted = 0;
        keycheck = ask;
        return -1;
    }else {
        retval = i2c_read_timeout_us(I2C_KBD_MOD, I2C_KBD_ADDR, (unsigned char *) &buff, 2, false, I2C_KBD_TIMEOUT);
        if (retval == PICO_ERROR_GENERIC || retval == PICO_ERROR_TIMEOUT) {
            return kbd_failed();
        }
        if (keycheck == 2) {
            if ((buff & 0xff) != REG_BATTERY) {
                kbd_log("strange battery reply ", buff);
                return kbd_failed();
            }
            battery_reply = buff >> 8;
            kbd_answered();
            return -1;
        }
        if (keycheck == 3) {
            version_reply = (buff & 0xff) ? 0 : buff >> 8;
            kbd_answered();
            return -1;
        }
        // The low byte is 1 to 4 with a key. Anything else means that we are out of step
        if (buff != 0 && ((buff & 0xff) < 1 || (buff & 0xff) > 4)) {
            kbd_log("strange reply ", buff);
            return kbd_failed();
        }
        kbd_answered();
    }
    if(buff!=0) {
        int state = buff & 0xff, key = buff >> 8; // 1 pressed, 2 held, 3 released
        if (key == 0xA5) i2c_kbd_ctrl = (state != 3);
        else if (key == 0xA1) i2c_kbd_alt = (state != 3);
        else if (key == 0xA2 || key == 0xA3) i2c_kbd_shift = (state != 3);
        if (sysrq_key(state, key, i2c_kbd_ctrl, i2c_kbd_shift))
            return -1;
        if (key == 0xA5 || key == 0xA1 || key == 0xA2 || key == 0xA3) ;
        else if((buff & 0xff)==1) {//pressed
            c = buff >> 8;
            int realc = -1;
            switch (c) {
                case 0xA1:
                case 0xA2:
                case 0xA3:
                case 0xA4:
                case 0xA5:
                case 0xC1: // caps lock: the keyboard does it by itself
                    realc = -1;//skip shift alt ctrl keys
                    break;
                default:
                    realc = c;
                    break;
            }
            c = realc;
            if(c>='a' && c<='z' && i2c_kbd_ctrl)c=c-'a'+1;
            else if(c>='A' && c<='Z' && i2c_kbd_ctrl)c=c-'A'+1; // caps lock
        }
        return c;
    }
    return -1;
}

int I2C_Send_RegData(int i2caddr,int reg,char command){
    int retval;
    unsigned char I2C_Send_Buffer[2];
    I2C_Send_Buffer[0]=reg;
    I2C_Send_Buffer[1]=command;
    uint8_t I2C_Sendlen=2;
    uint16_t  I2C_Timeout=1000;

    retval=i2c_write_timeout_us(I2C_KBD_MOD, (uint8_t)i2caddr, (uint8_t *)I2C_Send_Buffer, I2C_Sendlen,false, I2C_Timeout*1000);

    if ( retval == PICO_ERROR_GENERIC || retval == PICO_ERROR_TIMEOUT) {
        printf( "I2C_Send_RegData write error\n");
        return -1;
    }
    return 0;
}

