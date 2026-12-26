#ifndef I2C_KEYBOARD_H
#define I2C_KEYBOARD_H
#include <pico/stdlib.h>
#include <pico/platform.h>
#include <hardware/gpio.h>
#include <hardware/i2c.h>

#define I2C_KBD_MOD i2c1
#define I2C_KBD_SDA 6
#define I2C_KBD_SCL 7

// The keyboard chip has been seen to stop answering until its power was cut, so don't
// push it. At 10 kHz a transfer would take half of the timer interrupt's time.
#define I2C_KBD_SPEED  100000
#define I2C_KBD_GAP 15000 // us from one transfer to the next, two make a poll

#define I2C_KBD_ADDR 0x1F

void init_i2c_kbd();
extern volatile uint8_t i2c_kbd_kill;
int read_i2c_kbd();
extern uint8_t i2c_kbd_shift;
extern uint8_t i2c_kbd_ctrl;
extern uint8_t i2c_kbd_alt;
void i2c_kbd_ask_battery(void);
int i2c_kbd_battery(void);
void i2c_kbd_ask_version(void);
int i2c_kbd_version(void);
void i2c_kbd_rest(void);
int i2c_kbd_power_off(uint8_t seconds);
int I2C_Send_RegData(int i2caddr,int reg,char command);

#endif