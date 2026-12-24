#include "all.h"
#define I2C_KBD_ADDR 0
int read_i2c_kbd(void); int I2C_Send_RegData(int,int,char);
extern uint8_t i2c_kbd_shift,i2c_kbd_alt,i2c_kbd_ctrl;
