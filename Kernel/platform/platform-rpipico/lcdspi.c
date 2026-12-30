#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <timer.h>

#include <stdbool.h>
#include <stdlib.h>
#include <stdarg.h>
#include <blkdev.h>

#include "picosdk.h"
#include "config.h"
#include <hardware/spi.h>
#include "hardware/timer.h"
#include <ctype.h>
#include "lcdspi.h"
#include "i2ckbd.h"
#include "beep.h"
#include "pico_ioctl.h"
#include "pico/multicore.h"
////////////////////**************************************fonts
#define FONT_TABLE_SIZE 16

#include "fonts/font1.h"
#include "fonts/Misc_12x20_LE.h"
#include "fonts/Hom_16x24_LE.h"
#include "fonts/Fnt_10x16.h"
#include "fonts/Inconsola.h"
#include "fonts/ArialNumFontPlus.h"
#include "fonts/Font_8x6.h"
#include "fonts/arial_bold.h"
#include "fonts/smallfont.h"
#include "fonts/font5x8.h"

unsigned char *FontTable[FONT_TABLE_SIZE] = {(unsigned char *) font1,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
                                             NULL,
};

static short gui_font;
static int gui_fcolour;
static int gui_bcolour;
static short CurrentX = 0, CurrentY = 0; // the current default position for the next char to be written
static short gui_font_width, gui_font_height;
static short HRes = 0;
static short VRes = 0;
static char S_Height;
static char S_Width;

#ifdef HARDWARE_SCROLL
short offsetY = 0;
#endif
unsigned char LCDBuffer[320 * 3] = {0};// 1440 = 480*3, 320*3 = 960

void __not_in_flash_func(spi_write_fast)(spi_inst_t *spi, const uint8_t *src, size_t len) {
    // Write to TX FIFO whilst ignoring RX, then clean up afterward. When RX
    // is full, PL022 inhibits RX pushes, and sets a sticky flag on
    // push-on-full, but continues shifting. Safe if SSPIMSC_RORIM is not set.
    for (size_t i = 0; i < len; ++i) {
        while (!spi_is_writable(spi))
            tight_loop_contents();
        spi_get_hw(spi)->dr = (uint32_t) src[i];
    }
}

void __not_in_flash_func(spi_finish)(spi_inst_t *spi) {
    // Drain RX FIFO, then wait for shifting to finish (which may be *after*
    // TX FIFO drains), then drain RX FIFO again
    while (spi_is_readable(spi))
        (void) spi_get_hw(spi)->dr;
    while (spi_get_hw(spi)->sr & SPI_SSPSR_BSY_BITS)
        tight_loop_contents();
    while (spi_is_readable(spi))
        (void) spi_get_hw(spi)->dr;

    // Don't leave overrun flag set
    spi_get_hw(spi)->icr = SPI_SSPICR_RORIC_BITS;
}

int GetFontWidth(int fnt) {
    return FontTable[fnt >> 4][0] * (fnt & 0b1111);
}

int GetFontHeight(int fnt) {
    return FontTable[fnt >> 4][1] * (fnt & 0b1111);
}

void init_fonts() {
    FontTable[0] = (unsigned char *) font1;

}

void SetFont(int fnt) {
    if (FontTable[fnt >> 4] == NULL) panic("Invalid font number,max is 15");
    gui_font_width = FontTable[fnt >> 4][0] * (fnt & 0b1111);
    gui_font_height = FontTable[fnt >> 4][1] * (fnt & 0b1111);


    S_Height = VRes / gui_font_height;
    S_Width = HRes / gui_font_width;

    gui_font = fnt;

}

void DefineRegionSPI(int xstart, int ystart, int xend, int yend, int rw) {
    unsigned char coord[4];
    lcd_spi_lower_cs();
    gpio_put(Pico_LCD_DC, 0);//gpio_put(Pico_LCD_DC,0);
    HWSendSPI(&(uint8_t) {ILI9341_COLADDRSET}, 1);
    gpio_put(Pico_LCD_DC, 1);
    coord[0] = xstart >> 8;
    coord[1] = xstart;
    coord[2] = xend >> 8;
    coord[3] = xend;
    HWSendSPI(coord, 4);//		HAL_SPI_Transmit(&hspi3,coord,4,500);
    gpio_put(Pico_LCD_DC, 0);
    HWSendSPI(&(uint8_t) {ILI9341_PAGEADDRSET}, 1);
    gpio_put(Pico_LCD_DC, 1);
    coord[0] = ystart >> 8;
    coord[1] = ystart;
    coord[2] = yend >> 8;
    coord[3] = yend;
    HWSendSPI(coord, 4);//		HAL_SPI_Transmit(&hspi3,coord,4,500);
    gpio_put(Pico_LCD_DC, 0);
    if (rw) {
        HWSendSPI(&(uint8_t) {ILI9341_MEMORYWRITE}, 1);
    } else {
        HWSendSPI(&(uint8_t) {ILI9341_RAMRD}, 1);
    }
    gpio_put(Pico_LCD_DC, 1);
}

void ReadBufferSPI(int x1, int y1, int x2, int y2, unsigned char *p) {
    int r, N, t;
    unsigned char h, l;
//	PInt(x1);PIntComma(y1);PIntComma(x2);PIntComma(y2);PRet();
    // make sure the coordinates are kept within the display area
    if (x2 <= x1) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y2 <= y1) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x1 < 0) x1 = 0;
    if (x1 >= HRes) x1 = HRes - 1;
    if (x2 < 0) x2 = 0;
    if (x2 >= HRes) x2 = HRes - 1;
    if (y1 < 0) y1 = 0;
    if (y1 >= VRes) y1 = VRes - 1;
    if (y2 < 0) y2 = 0;
    if (y2 >= VRes) y2 = VRes - 1;
    N = (x2 - x1 + 1) * (y2 - y1 + 1) * 3;

    DefineRegionSPI(x1, y1, x2, y2, 0);

    //spi_init(Pico_LCD_SPI_MOD, 6000000);
    spi_set_baudrate(Pico_LCD_SPI_MOD, 6000000);
    //spi_read_data_len(p, 1);
    HWReadSPI((uint8_t *) p, 1);
    r = 0;
    HWReadSPI((uint8_t *) p, N);
    gpio_put(Pico_LCD_DC, 0);
    lcd_spi_raise_cs();
    spi_set_baudrate(Pico_LCD_SPI_MOD, LCD_SPI_SPEED);
    r = 0;

    while (N) {
        h = (uint8_t) p[r + 2];
        l = (uint8_t) p[r];
        p[r] = h;//(h & 0xF8);
        p[r + 2] = l;//(l & 0xF8);
        r += 3;
        N -= 3;
    }
}

void DrawBufferSPI(int x1, int y1, int x2, int y2, unsigned char *p) {
    union colourmap {
        char rgbbytes[4];
        unsigned int rgb;
    } c;
    unsigned char q[3];
    int i, t;
    if (x2 <= x1) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y2 <= y1) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x1 < 0) x1 = 0;
    if (x1 >= HRes) x1 = HRes - 1;
    if (x2 < 0) x2 = 0;
    if (x2 >= HRes) x2 = HRes - 1;
    if (y1 < 0) y1 = 0;
    if (y1 >= VRes) y1 = VRes - 1;
    if (y2 < 0) y2 = 0;
    if (y2 >= VRes) y2 = VRes - 1;
    i = (x2 - x1 + 1) * (y2 - y1 + 1);
    DefineRegionSPI(x1, y1, x2, y2, 1);
    while (i--) {
        c.rgbbytes[0] = *p++; //this order swaps the bytes to match the .BMP file
        c.rgbbytes[1] = *p++;
        c.rgbbytes[2] = *p++;
        // convert the colours to 565 format
        // convert the colours to 565 format
#ifdef ILI9488
        q[0] = c.rgbbytes[2];
        q[1] = c.rgbbytes[1];
        q[2] = c.rgbbytes[0];
#endif
        HWSendSPI(q, 3);
    }
    lcd_spi_raise_cs();

}

//Print the bitmap of a char on the video output
//    x, y - the top left of the char
//    width, height - size of the char's bitmap
//    scale - how much to scale the bitmap
//	  fc, bc - foreground and background colour
//    bitmap - pointer to the bitmap
void DrawBitmapSPI(int x1, int y1, int width, int height, int scale, int fc, int bc, unsigned char *bitmap) {
    int i, j, k, m, n;
    char f[3], b[3];
    int vertCoord, horizCoord, XStart, XEnd, YEnd;
    char *p = 0;
    union colourmap {
        char rgbbytes[4];
        unsigned int rgb;
    } c;
#ifdef HARDWARE_SCROLL
    y1 += offsetY; y1 = y1 %LCD_REAL_HEIGHT;
#endif
    if (x1 >= HRes || y1 >= VRes || x1 + width * scale < 0 || y1 + height * scale < 0)return;
    // adjust when part of the bitmap is outside the displayable coordinates
    vertCoord = y1;
    if (y1 < 0) y1 = 0;                                 // the y coord is above the top of the screen
    XStart = x1;
    if (XStart < 0) XStart = 0;                            // the x coord is to the left of the left marginn
    XEnd = x1 + (width * scale) - 1;
    if (XEnd >= HRes) XEnd = HRes - 1; // the width of the bitmap will extend beyond the right margin
    YEnd = y1 + (height * scale) - 1;
    if (YEnd >= VRes) YEnd = VRes - 1;// the height of the bitmap will extend beyond the bottom margin

#ifdef ILI9488
    // convert the colours to 565 format
    f[0] = (fc >> 16);
    f[1] = (fc >> 8) & 0xFF;
    f[2] = (fc & 0xFF);
    b[0] = (bc >> 16);
    b[1] = (bc >> 8) & 0xFF;
    b[2] = (bc & 0xFF);

#endif
    //printf("DrawBitmapSPI-> XStart %d, y1 %d, XEnd %d, YEnd %d\n",XStart,y1,XEnd,YEnd);
    DefineRegionSPI(XStart, y1, XEnd, YEnd, 1);

    n = 0;
    for (i = 0; i < height; i++) {                                   // step thru the font scan line by line
        for (j = 0; j < scale; j++) {                                // repeat lines to scale the font
            if (vertCoord++ < 0) continue;                           // we are above the top of the screen
            if (vertCoord > VRes) {                                  // we have extended beyond the bottom of the screen
                lcd_spi_raise_cs();                                  //set CS high
                return;
            }
            horizCoord = x1;
            for (k = 0; k < width; k++) {                            // step through each bit in a scan line
                for (m = 0; m < scale; m++) {                        // repeat pixels to scale in the x axis
                    if (horizCoord++ < 0) continue;                  // we have not reached the left margin
                    if (horizCoord > HRes) continue;                 // we are beyond the right margin
                    if ((bitmap[((i * width) + k) / 8] >> (((height * width) - ((i * width) + k) - 1) % 8)) & 1) {
                        HWSendSPI((uint8_t *) &f, 3);
                    } else {
                        if (bc == -1) {
                            c.rgbbytes[0] = p[n];
                            c.rgbbytes[1] = p[n + 1];
                            c.rgbbytes[2] = p[n + 2];
#ifdef ILI9488
                            b[0] = c.rgbbytes[2];
                            b[1] = c.rgbbytes[1];
                            b[2] = c.rgbbytes[0];
#endif
                        }
                        HWSendSPI((uint8_t *) &b, 3);
                    }
                    n += 3;
                }
            }
        }
    }
    lcd_spi_raise_cs();                                  //set CS high

}

// Draw a filled rectangle with hardware scroll
// auto split y2 coord over LCD_REAL_HEIGHT rect to be two rects
// all the Y coordinates should be circled
//    x1, y1, x2, y2 - the coordinates
//    c - the colour
//    finish -- whether should finish the spi and disable LCD_CS
void DrawRectangleSPI(int x1, int y1, int x2, int y2, int c) {
    // convert the colours to 565 format
    unsigned char col[3];
    if (x1 == x2 && y1 == y2) {
        if (x1 < 0) return;
        if (x1 >= HRes) return;
        if(y1 < 0)  {y1 = LCD_REAL_HEIGHT+y1;}
        if(y1 >= VRes) {y1 = y1 % LCD_REAL_HEIGHT;}
        y1 += offsetY;
        y1 = y1 % LCD_REAL_HEIGHT;
        y2 = y1;
        DefineRegionSPI(x1, y1, x2, y2, 1);
#ifdef ILI9488
        col[0] = (c >> 16);
        col[1] = (c >> 8) & 0xFF;
        col[2] = (c & 0xFF);
#endif
        HWSendSPI(col, 3);
    } else {
        int i, t, y;
        unsigned char *p;
        // make sure the coordinates are kept within the display area
        if (x2 <= x1) {
            t = x1;
            x1 = x2;
            x2 = t;
        }
        if (y2 <= y1) {
            t = y1;
            y1 = y2;
            y2 = t;
        }
        if (x1 < 0) x1 = 0;
        if (x1 >= HRes) x1 = HRes - 1;
        if (x2 < 0) x2 = 0;
        if (x2 >= HRes) x2 = HRes - 1;

        y1 += offsetY;
        y2 += offsetY;

        if (y2 >= VRes) {
            if(y1 < VRes){ // 分割
                int ov_y = y2 - VRes;
                // the recursive call adds offsetY again, so take it off here
                DrawRectangleSPI(x1, -offsetY, x2, ov_y - offsetY, c);
                y2 = VRes - 1;
            }else{
                y1 = y1 % LCD_REAL_HEIGHT;
                y2 = y2 % LCD_REAL_HEIGHT;
            }
        }

        if (y1 < 0) { y1 = VRes + y1; }
        if (y1 >= VRes) { y1 = y1 % LCD_REAL_HEIGHT;}
        if (y2 < 0) { y2 = VRes + y2;}


        DefineRegionSPI(x1, y1, x2, y2, 1);
#ifdef ILI9488
        i = x2 - x1 + 1;
        i *= 3;
        p = LCDBuffer;
        col[0] = (c >> 16);
        col[1] = (c >> 8) & 0xFF;
        col[2] = (c & 0xFF);
        for (t = 0; t < i; t += 3) {
            p[t] = col[0];
            p[t + 1] = col[1];
            p[t + 2] = col[2];
        }
        for (y = y1; y <= y2; y++) {
            spi_write_fast(Pico_LCD_SPI_MOD, p, i);
        }
#endif
    }

    spi_finish(Pico_LCD_SPI_MOD);
    lcd_spi_raise_cs();

}

/******************************************************************************************
 Print a char on the LCD display
 Any characters not in the font will print as a space.
 The char is printed at the current location defined by CurrentX and CurrentY
*****************************************************************************************/
void GUIPrintChar(int fnt, int fc, int bc, char c, int orientation) {
    unsigned char *p, *fp, *np = NULL;
    int  modx, mody, scale = fnt & 0b1111;
    int height, width;

    // to get the +, - and = chars for font 6 we fudge them by scaling up font 1
    if ((fnt & 0xf0) == 0x50 && (c == '-' || c == '+' || c == '=')) {
        fp = (unsigned char *) FontTable[0];
        //scale = scale * 4;
    } else
        fp = (unsigned char *) FontTable[fnt >> 4];

    height = fp[1];
    width = fp[0];
    modx = mody = 0;
    //printf("fp %d, c %d ,height %d width %d\n",fp,c, height,width);

    if (c >= fp[2] && c < fp[2] + fp[3]) {
        p = fp + 4 + (int) (((c - fp[2]) * height * width) / 8);
        //printf("p = %d\n",p);
        np = p;

        DrawBitmapSPI(CurrentX + modx, CurrentY+mody,width, height, scale, fc, bc, np);
    } else {
        DrawRectangleSPI(CurrentX + modx,  CurrentY+mody, CurrentX + modx + (width * scale) - 1,
                          CurrentY + mody + (height * scale) - 1, bc);
    }

    if (orientation == ORIENT_NORMAL) CurrentX += width * scale;

}
#ifdef HARDWARE_SCROLL
void setScrollArea(uint16_t topFixedArea, uint16_t bottomFixedArea) {

  spi_write_command(0x33); // Vertical HWScroll definition
  spi_write_data(topFixedArea >> 8);
  spi_write_data(topFixedArea);
  spi_write_data(LCD_REAL_HEIGHT >> 8);
  spi_write_data(LCD_REAL_HEIGHT & 0xff);
  spi_write_data(bottomFixedArea >> 8);
  spi_write_data(bottomFixedArea);

}

void HWScroll(uint16_t pixels) {
    spi_write_command(0x37); // Vertical scrolling start address
    spi_write_data(pixels >> 8);
    spi_write_data(pixels & 0xFF);
}

#else
unsigned char scrollbuff[LCD_WIDTH*3];
#endif


void ScrollLCDSPI(int lines) {
    if (lines == 0)return;
#ifdef HARDWARE_SCROLL
    if (lines > 0) {
        HWScroll(offsetY);
    }

    spi_finish(Pico_LCD_SPI_MOD);
    lcd_spi_raise_cs();
#else

    if (lines >= 0) {
        for (int i = 0; i < VRes - lines; i++) {
            ReadBufferSPI(0, i + lines, HRes - 1, i + lines, scrollbuff);
            DrawBufferSPI(0, i, HRes - 1, i, scrollbuff);
        }
        DrawRectangleSPI(0, VRes - lines, HRes - 1, VRes - 1, gui_bcolour); // erase the lines to be scrolled off
    } else {
        lines = -lines;
        for (int i = VRes - 1; i >= lines; i--) {
            ReadBufferSPI(0, i - lines, HRes - 1, i - lines, scrollbuff);
            DrawBufferSPI(0, i, HRes - 1, i, scrollbuff);
        }
        DrawRectangleSPI(0, 0, HRes - 1, lines - 1, gui_bcolour); // erase the lines introduced at the top
    }
#endif

}

/******************************************************************************************
 The terminal, understanding VT52 and the more common ANSI sequences. It has a choice of
 text sizes. The text is kept in a ring of lines. With CONFIG_SCROLLBACK (cmake
 -DSCROLLBACK=ON) there are more than fit on the display, to scroll back to: 13kB more
 for each screen. Without it only what is on show is kept.
*****************************************************************************************/
#ifndef CONFIG_SCROLLBACK
#define SB_LINES 40 // the most rows in term_fonts
#elif PICO_RP2040
#define SB_LINES 60 // short of memory
#else
#define SB_LINES 200
#endif
#define MAX_COLS 80

// The heights of the cells must divide LCD_REAL_HEIGHT, for the scrolling
static const struct term_font {
    uint8_t cols, rows;
    uint8_t cell_w, cell_h;
    uint8_t top;               // blank lines above the character
    const unsigned char *font; // width, height, first character, how many, then the pixels
} term_fonts[] = {
    { 40, 26, 8, 12, 0, font1 },
    { 32, 20, 10, 16, 0, Fnt_10x16 },
    { 53, 40, 6, 8, 0, F_6x8_LE },
    { 64, 40, 5, 8, 0, font5x8 },
    { 80, 40, 4, 8, 1, (const unsigned char *) TinyFont },
};

#define ESC_PARAMS 4

// One for each virtual screen. Only the one on show may touch the display.
struct screen {
    const struct term_font *tf;
    int sb_top;            // number of the line at the top of the screen
    int sb_view;           // how many lines we are scrolled back
    uint8_t term_row;
    uint8_t term_col;      // TERM_COLS: the next character goes on a new line
    bool cursor_on;        // the cursor is on the screen now
    bool cursor_hidden;    // by request
    bool used;             // something was written to it
    bool esc_private;
    bool picture;          // a program draws on it: the text waits
    bool black;            // and the display was cleared since it did
    enum { TEXT, ESC, VT52_ROW, VT52_COL, SKIP, CSI } term_state;
    uint8_t esc_row;
    uint8_t esc_count;
    uint16_t esc_param[ESC_PARAMS];
    uint8_t sb_text[SB_LINES][MAX_COLS];
};

static struct screen screens[NUM_DEV_TTY_LCD];
static struct screen *shown = &screens[0];
// The one being worked on. Set with interrupts off, by every way in to this code.
static struct screen *scr = &screens[0];

#define TERM_ROWS (scr->tf->rows)
#define TERM_COLS (scr->tf->cols)
#define CHAR_W (scr->tf->cell_w)
#define CHAR_H (scr->tf->cell_h)

static uint8_t *term_line(int row) {
    return scr->sb_text[(scr->sb_top + row) % SB_LINES];
}

// One line of pixels of a character cell, as 3 bytes for each pixel
static unsigned char *term_pixels(unsigned char *p, uint8_t c, int y, int fc, int bc) {
    const unsigned char *font = scr->tf->font;
    int w = font[0], h = font[1];
    int bit = -1;

    y -= scr->tf->top;
    c -= font[2];
    if (c < font[3] && y >= 0 && y < h)
        bit = (c * h + y) * w;
    for (int x = 0; x < CHAR_W; x++) {
        bool on = bit >= 0 && x < w && (font[4 + ((bit + x) >> 3)] << ((bit + x) & 7)) & 0x80;
        int colour = on ? fc : bc;
        *p++ = colour >> 16;
        *p++ = colour >> 8;
        *p++ = colour;
    }
    return p;
}

// Paint pixel rows y1 to y2 from the saved text, a row at a time. Much quicker than
// drawing the screen character by character.
static void term_paint(int y1, int y2) {
    if (scr != shown)
        return;
    for (int y = y1; y <= y2; y++) {
        int py = (y + offsetY) % LCD_REAL_HEIGHT;
        int row = y / CHAR_H;
        const uint8_t *text = row < TERM_ROWS ? term_line(row - scr->sb_view + SB_LINES) : NULL;
        unsigned char *p = LCDBuffer;

        memset(LCDBuffer, 0, sizeof(LCDBuffer));
        if (text)
            for (int col = 0; col < TERM_COLS; col++)
                p = term_pixels(p, text[col], y % CHAR_H, gui_fcolour, gui_bcolour);
        DefineRegionSPI(0, py, LCD_WIDTH - 1, py, 1);
        spi_write_fast(Pico_LCD_SPI_MOD, LCDBuffer, LCD_WIDTH * 3);
        spi_finish(Pico_LCD_SPI_MOD);
        lcd_spi_raise_cs();
    }
}

// Go back this many lines, or forward if negative
static void sb_scroll(int lines) {
#ifdef CONFIG_SCROLLBACK
    if (scr->picture)
        return;
    int view = scr->sb_view + lines;
    int max = scr->sb_top < SB_LINES - TERM_ROWS ? scr->sb_top : SB_LINES - TERM_ROWS;

    if (view > max) view = max;
    if (view < 0) view = 0;
    if (view != scr->sb_view) {
        scr->sb_view = view;
        scr->cursor_on = false; // painted over
        term_paint(0, LCD_HEIGHT - 1);
    }
#endif
}

static void term_draw(uint8_t c, int fc, int bc) {
    if (scr != shown)
        return;
    int x = scr->term_col * CHAR_W;
    int y = (scr->term_row * CHAR_H + offsetY) % LCD_REAL_HEIGHT;
    unsigned char *p = LCDBuffer;

    for (int i = 0; i < CHAR_H; i++)
        p = term_pixels(p, c, i, fc, bc);
    DefineRegionSPI(x, y, x + CHAR_W - 1, y + CHAR_H - 1, 1);
    spi_write_fast(Pico_LCD_SPI_MOD, LCDBuffer, p - LCDBuffer);
    spi_finish(Pico_LCD_SPI_MOD);
    lcd_spi_raise_cs();
}

// Blank columns from col1 up to but not including col2
static void term_clear(int row, int col1, int col2) {
    if (col1 >= col2)
        return;
    memset(term_line(row) + col1, ' ', col2 - col1);
    if (scr == shown)
        DrawRectangleSPI(col1 * CHAR_W, row * CHAR_H, col2 * CHAR_W - 1, (row + 1) * CHAR_H - 1, gui_bcolour);
}

static void term_clear_rows(int row1, int row2) {
    for (int row = row1; row < row2; row++)
        term_clear(row, 0, TERM_COLS);
}

static void term_newline(void) {
    if (scr->term_row < TERM_ROWS - 1) {
        scr->term_row++;
        return;
    }
    // Blank everything that is about to come into view, then move the display down
    if (scr == shown) {
        DrawRectangleSPI(0, TERM_ROWS * CHAR_H, HRes - 1, LCD_HEIGHT + CHAR_H - 1, gui_bcolour);
        offsetY += CHAR_H;
        if (offsetY >= LCD_REAL_HEIGHT)
            offsetY -= LCD_REAL_HEIGHT;
        ScrollLCDSPI(CHAR_H);
    }
    scr->sb_top++;
    memset(term_line(TERM_ROWS - 1), ' ', TERM_COLS);
}

// Insert (or delete) n lines at row, moving the ones below
static void term_insert(int row, int n, bool del) {
    int keep = TERM_ROWS - row - n;
    if (keep < 0) keep = 0;
    if (del)
        for (int i = 0; i < keep; i++)
            memcpy(term_line(row + i), term_line(row + i + n), TERM_COLS);
    else
        for (int i = keep - 1; i >= 0; i--)
            memcpy(term_line(row + i + n), term_line(row + i), TERM_COLS);
    for (int i = del ? row + keep : row; i < (del ? TERM_ROWS : TERM_ROWS - keep); i++)
        memset(term_line(i), ' ', TERM_COLS);
    term_paint(row * CHAR_H, TERM_ROWS * CHAR_H - 1);
}

// Erase to the end (0), from the start (1), or everything (2)
static void term_erase_line(int how) {
    int col = scr->term_col < TERM_COLS ? scr->term_col : TERM_COLS - 1;
    term_clear(scr->term_row, how ? 0 : scr->term_col, how == 1 ? col + 1 : TERM_COLS);
}

static void term_erase_screen(int how) {
    term_erase_line(how);
    if (how)
        term_clear_rows(0, scr->term_row);
    if (how != 1)
        term_clear_rows(scr->term_row + 1, TERM_ROWS);
}

static void term_goto(int row, int col) {
    if (row < 0) row = 0;
    if (row > TERM_ROWS - 1) row = TERM_ROWS - 1;
    if (col < 0) col = 0;
    if (col > TERM_COLS - 1) col = TERM_COLS - 1;
    scr->term_row = row;
    scr->term_col = col;
}

static void term_vt52(uint8_t c) {
    scr->term_state = TEXT;
    switch (c) {
        case 'A': term_goto(scr->term_row - 1, scr->term_col); break;
        case 'B': term_goto(scr->term_row + 1, scr->term_col); break;
        case 'C': term_goto(scr->term_row, scr->term_col + 1); break;
        case 'D': term_goto(scr->term_row, scr->term_col - 1); break;
        case 'E': term_clear_rows(0, TERM_ROWS); break;  // like Kernel/vt.c
        case 'H': term_goto(0, 0); break;
        case 'I':
        case 'M':  // the same in ANSI
            if (scr->term_row) scr->term_row--;
            else term_insert(0, 1, false);
            break;
        case 'J': term_erase_screen(0); break;
        case 'K': term_erase_line(0); break;
        case 'Y': scr->term_state = VT52_ROW; break;
        case 'a':  // attributes and colours, one byte each
        case 'b':
        case 'c':
        case '(':  // ANSI character sets
        case ')': scr->term_state = SKIP; break;
        case 'e': scr->cursor_hidden = false; break;
        case 'f': scr->cursor_hidden = true; break;
        case '[':
            scr->term_state = CSI;
            memset(scr->esc_param, 0, sizeof(scr->esc_param));
            scr->esc_count = 0;
            scr->esc_private = false;
            break;
    }
}

static void term_csi(uint8_t c) {
    int n = scr->esc_param[0] ? scr->esc_param[0] : 1;

    if (c >= '0' && c <= '9') {
        if (scr->esc_count < ESC_PARAMS && scr->esc_param[scr->esc_count] < 1000)
            scr->esc_param[scr->esc_count] = scr->esc_param[scr->esc_count] * 10 + c - '0';
        return;
    }
    if (c == ';') {
        if (scr->esc_count < ESC_PARAMS) scr->esc_count++;
        return;
    }
    if (c < '@') {
        scr->esc_private = true;
        return;
    }
    scr->term_state = TEXT;
    if (scr->esc_private) {
        if (scr->esc_param[0] == 25 && (c == 'h' || c == 'l'))
            scr->cursor_hidden = (c == 'l');
        return;
    }
    if (n > TERM_ROWS && (c == 'L' || c == 'M')) n = TERM_ROWS;
    switch (c) {
        case 'A': term_goto(scr->term_row - n, scr->term_col); break;
        case 'B': term_goto(scr->term_row + n, scr->term_col); break;
        case 'C': term_goto(scr->term_row, scr->term_col + n); break;
        case 'D': term_goto(scr->term_row, scr->term_col - n); break;
        case 'G': term_goto(scr->term_row, n - 1); break;
        case 'H':
        case 'f': term_goto(n - 1, scr->esc_param[1] - 1); break;
        case 'J': if (scr->esc_param[0] <= 2) term_erase_screen(scr->esc_param[0]); break;
        case 'K': if (scr->esc_param[0] <= 2) term_erase_line(scr->esc_param[0]); break;
        case 'L': if (scr->term_row + n > TERM_ROWS) n = TERM_ROWS - scr->term_row; term_insert(scr->term_row, n, false); break;
        case 'M': if (scr->term_row + n > TERM_ROWS) n = TERM_ROWS - scr->term_row; term_insert(scr->term_row, n, true); break;
    }
}

static void term_putc(uint8_t c) {
    switch (c) {
        case 0x1B: scr->term_state = ESC; return;
        case '\r': scr->term_col = 0; return;
        case '\n': term_newline(); return;
        case '\t':
            term_goto(scr->term_row, (scr->term_col | 7) + 1);
            return;
        case '\b':
            // Wraps back to the previous line: line editing depends on that
            if (scr->term_col)
                scr->term_col--;
            else if (scr->term_row) {
                scr->term_row--;
                scr->term_col = TERM_COLS - 1;
            }
            return;
    }
    // The other control characters, such as bell, have nothing to show
    if (c < ' ')
        return;
    switch (scr->term_state) {
        case ESC: term_vt52(c); return;
        case CSI: term_csi(c); return;
        case SKIP: scr->term_state = TEXT; return;
        case VT52_ROW: scr->esc_row = c - ' '; scr->term_state = VT52_COL; return;
        case VT52_COL: term_goto(scr->esc_row, c - ' '); scr->term_state = TEXT; return;
        default: break;
    }
    if (scr->term_col >= TERM_COLS) {
        scr->term_col = 0;
        term_newline();
    }
    term_line(scr->term_row)[scr->term_col] = c;
    term_draw(c, gui_fcolour, gui_bcolour);
    scr->term_col++;
}

///////=----------------------------------------===//////
void lcd_clear() {
    DrawRectangleSPI(0, 0, HRes - 1, VRes - 1, BLACK);
}

/******************************************************************************************
 Flashing block cursor, driven by the keyboard poll in the timer interrupt. If it stops
 flashing, interrupts are off and the system is dead.
*****************************************************************************************/
#define CURSOR_FLASH (TICKSPERSEC / 2)
#define CURSOR_DELAY (TICKSPERSEC / 40) // show it this soon after output stops

static uint8_t cursor_ticks = CURSOR_DELAY;

static void cursor_draw(bool on) {
    uint8_t col = scr->term_col;
    // After the last column the cursor waits there until the next character wraps
    if (scr->term_col >= TERM_COLS) scr->term_col = TERM_COLS - 1;
    uint8_t c = term_line(scr->term_row)[scr->term_col];
    term_draw(c, on ? gui_bcolour : gui_fcolour, on ? gui_fcolour : gui_bcolour);
    scr->term_col = col;
    scr->cursor_on = on;
}

static void cursor_tick(void) {
    if (scr->picture || scr->sb_view || (scr->cursor_hidden && !scr->cursor_on) || --cursor_ticks)
        return;
    cursor_ticks = CURSOR_FLASH;
    cursor_draw(!scr->cursor_on);
}

// Paint the whole display from the text of the current screen
static void term_repaint(void) {
    if (scr != shown)
        return;
    // The scroll position must be a whole number of lines
    offsetY = 0;
    HWScroll(0);
    scr->cursor_on = false;
    cursor_ticks = CURSOR_DELAY;
    term_paint(0, LCD_HEIGHT - 1);
}

static void picture_start(void) {
    offsetY = 0;
    HWScroll(0);
    scr->cursor_on = false;
    scr->black = true;
    DrawRectangleSPI(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1, BLACK);
}

// The picture of a program, which has checked all its addresses. One row at a time, so
// that keys and sound do not have to wait: anything can happen to the screen in between.
int lcd_draw(uint8_t devn, const struct lcd_picture *p) {
    struct screen *s = &screens[devn - 1];
    bool black;
    irqflags_t irq = di();
    if (!p) {
        if (s->picture) {
            scr = s;
            s->picture = false;
            term_repaint();
        }
        irqrestore(irq);
        return s != shown;
    }
    if (!s->picture) {
        scr = s;
        s->used = s->picture = true;
        s->sb_view = 0;
        if (s == shown)
            picture_start();
    }
    black = s->black;
    if (s == shown)
        s->black = false;
    irqrestore(irq);
    for (int y = 0; y < p->h; y++) {
        int from = 0, to = p->w;
        const uint8_t *row = p->pixels + y * p->stride;
        if (p->rows) {
            from = p->rows[2 * y];
            if (to > p->rows[2 * y + 1])
                to = p->rows[2 * y + 1];
        }
        if (from >= to)
            continue;
        irq = di();
        if (s != shown || !s->picture) {
            irqrestore(irq);
            return 1;
        }
        unsigned char *q = LCDBuffer;
        for (int x = from; x < to; x++) {
            uint8_t c = p->bits == 8 ? row[x] : x & 1 ? row[x >> 1] & 15 : row[x >> 1] >> 4;
            const uint8_t *rgb = p->palette + 3 * c;
            *q++ = rgb[0];
            *q++ = rgb[1];
            *q++ = rgb[2];
        }
        DefineRegionSPI(p->x + from, p->y + y, p->x + to - 1, p->y + y, 1);
        spi_write_fast(Pico_LCD_SPI_MOD, LCDBuffer, q - LCDBuffer);
        spi_finish(Pico_LCD_SPI_MOD);
        lcd_spi_raise_cs();
        irqrestore(irq);
    }
    return s != shown ? 1 : black ? 2 : 0;
}

int lcd_shown(void) {
    return shown - screens + 1;
}

// Put another screen on the display
void lcd_show(uint8_t devn) {
    if (devn < 1 || devn > NUM_DEV_TTY_LCD || devn == lcd_shown())
        return;
    irqflags_t irq = di();
    shown->cursor_on = false;
    shown = scr = &screens[devn - 1];
    if (scr->picture) {
        picture_start();
        tty_picture(devn);
    } else
        term_repaint();
    irqrestore(irq);
}

void lcd_putc(uint8_t devn, uint8_t c) {
    // Typed characters are echoed from the timer interrupt. Keep that from
    // cutting in halfway through a character, which would mix up both the
    // commands sent to the display and the cursor position.
    irqflags_t irq = di();
    scr = &screens[devn - 1];
    scr->used = true;
    if (scr->picture) {
        scr->picture = false;
        term_repaint();
    }
    sb_scroll(-SB_LINES); // new output always shows the latest lines
    if (scr->cursor_on)
        cursor_draw(false);
    term_putc(c);
    if (scr == shown)
        cursor_ticks = CURSOR_DELAY;
    irqrestore(irq);
}

int lcd_text_size(uint8_t devn) {
    return (screens[devn - 1].tf->rows << 8) | screens[devn - 1].tf->cols;
}

static void term_reset(const struct term_font *font) {
    scr->tf = font;
    memset(scr->sb_text, ' ', sizeof(scr->sb_text));
    scr->sb_top = scr->sb_view = 0;
    scr->term_row = scr->term_col = 0;
    scr->term_state = TEXT;
    scr->cursor_on = scr->cursor_hidden = scr->picture = false;
}

// Change to the text size with this many columns, clearing the screen. The
// screens not used yet follow, so that one font command in /etc/rc does for all.
int lcd_set_columns(uint8_t devn, int cols) {
    for (int i = 0; i < sizeof(term_fonts) / sizeof(term_fonts[0]); i++) {
        if (term_fonts[i].cols != cols)
            continue;
        irqflags_t irq = di();
        for (int n = 0; n < NUM_DEV_TTY_LCD; n++) {
            scr = &screens[n];
            if (n == devn - 1 || !scr->used) {
                term_reset(&term_fonts[i]);
                term_repaint();
            }
        }
        irqrestore(irq);
        return 0;
    }
    return -1;
}

int  lcd_getc(uint8_t devn){
    //i2c keyboard
    static const char *pending = "";
    int c;

    if (devn != lcd_shown())
        return -1;
    scr = shown;
    cursor_tick();
    if (*pending) {
        return *pending++;
    }
    c = read_i2c_kbd();
    if (c < 0)
        return -1;
    beep_key();
    // Alt+1 or Ctrl+F1 for the first screen, and so on
    if ((i2c_kbd_alt && c > '0' && c <= '0' + NUM_DEV_TTY_LCD) ||
        (i2c_kbd_ctrl && c > 0x80 && c <= 0x80 + NUM_DEV_TTY_LCD)) {
        lcd_show(c & 0x0F);
        return -1;
    }
    // Shift+Up and Shift+Down scroll, or are page up and down for the program, as a PC
    // sends them. The keyboard may turn them into page up and down by itself.
    if (c == 0xD6 || (c == 0xB5 && i2c_kbd_shift)) {
#ifdef CONFIG_SCROLLBACK
        sb_scroll(TERM_ROWS / 2);
        return -1;
#else
        pending = "[5~";
        return 0x1B;
#endif
    }
    if (c == 0xD7 || (c == 0xB6 && i2c_kbd_shift)) {
#ifdef CONFIG_SCROLLBACK
        sb_scroll(-TERM_ROWS / 2);
        return -1;
#else
        pending = "[6~";
        return 0x1B;
#endif
    }
    sb_scroll(-SB_LINES);
    // Cursor keys as sent by a VT52, which is what TERM is set to
    switch (c) {
        case 0xB1: return 0x1B;           // Esc
        case 0xB5: pending = "A"; break;  // up
        case 0xB6: pending = "B"; break;  // down
        case 0xB7: pending = "C"; break;  // right
        case 0xB4: pending = "D"; break;  // left
        case 0xD2: pending = "H"; break;  // home
        case 0xD5: pending = "N"; break;  // end, as rl_edit() expects it
        case 0xD4: pending = "M"; break;  // delete, likewise
        default: return c;
    }
    return 0x1B;
}
void lcd_sleeping(uint8_t devn){

}
ttyready_t lcd_ready(uint8_t devn){
    return TTY_READY_NOW;
}

unsigned char __not_in_flash_func(HW1SwapSPI)(unsigned char data_out){
	unsigned char data_in=0;
	spi_write_read_blocking(spi1,&data_out,&data_in,1);
	return data_in;
}

void HWReadSPI(unsigned char *buff, int cnt) {
    spi_read_blocking(Pico_LCD_SPI_MOD, 0xff, buff, cnt);
}

void HWSendSPI(const unsigned char *buff, int cnt) {

    spi_write_blocking(Pico_LCD_SPI_MOD, buff, cnt);

}


void PinSetBit(int pin, unsigned int offset) {
    switch (offset) {
        case LATCLR:
            gpio_set_pulls(pin, false, false);
            gpio_pull_down(pin);
            gpio_put(pin, 0);
            return;
        case LATSET:
            gpio_set_pulls(pin, false, false);
            gpio_pull_up(pin);
            gpio_put(pin, 1);
            return;
        case LATINV:
            gpio_xor_mask(1 << pin);
            return;
        case TRISSET:
            gpio_set_dir(pin, GPIO_IN);
            sleep_us(2);
            return;
        case TRISCLR:
            gpio_set_dir(pin, GPIO_OUT);
            gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
            sleep_us(2);
            return;
        case CNPUSET:
            gpio_set_pulls(pin, true, false);
            return;
        case CNPDSET:
            gpio_set_pulls(pin, false, true);
            return;
        case CNPUCLR:
        case CNPDCLR:
            gpio_set_pulls(pin, false, false);
            return;
        case ODCCLR:
            gpio_set_dir(pin, GPIO_OUT);
            gpio_put(pin, 0);
            sleep_us(2);
            return;
        case ODCSET:
            gpio_set_pulls(pin, true, false);
            gpio_set_dir(pin, GPIO_IN);
            sleep_us(2);
            return;
        case ANSELCLR:
            gpio_set_function(pin, GPIO_FUNC_SIO);
            gpio_set_dir(pin, GPIO_IN);
            return;
        default:
            break;
            //printf("Unknown PinSetBit command");
    }
}

//important for read lcd memory
void ResetController(void) {
    PinSetBit(Pico_LCD_RST, LATSET);
    sleep_us(10000);
    PinSetBit(Pico_LCD_RST, LATCLR);
    sleep_us(10000);
    PinSetBit(Pico_LCD_RST, LATSET);
    sleep_us(200000);
}


void pico_lcd_init() {
#ifdef ILI9488
    ResetController();

    HRes = 320;
#ifdef HARDWARE_SCROLL
    VRes = 480; //logic vertical height
#else
    VRes = 320;
#endif
#if defined(CONFIG_PICOCALC)
    spi_write_command(0xF0);
    spi_write_data(0xC3);
    spi_write_command(0xF0);
    spi_write_data(0x96);
    spi_write_command(TFT_MADCTL);
    spi_write_data(0x48);
    spi_write_command(0x3A);
    spi_write_data(0x06);
    spi_write_command(0xB4);
    spi_write_data(0x00);
    //spi_write_command(0xB6); //RGB Control
    //spi_write_data(0x8A);
    //spi_write_data(0x07);
    //spi_write_data(0x27);	 //320 Gates
    spi_write_command(0xB7);
    spi_write_data(0xC6);
    spi_write_command(0xB9);
    spi_write_data(0x02);
    spi_write_data(0xE0);
    spi_write_command(0xC0);
    spi_write_data(0x80);
    spi_write_data(0x06);
    spi_write_command(0xC1);
    spi_write_data(0x15);
    spi_write_command(0xC2);
    spi_write_data(0xA7);
    spi_write_command(0xC5);//VCOM
    spi_write_data(0x04);
    spi_write_command(0xE8);
    spi_write_data(0x40);
    spi_write_data(0x8A);
    spi_write_data(0x00);
    spi_write_data(0x00);
    spi_write_data(0x29);
    spi_write_data(0x19);
    spi_write_data(0xAA);
    spi_write_data(0x33);
    spi_write_command(0xE0);
    spi_write_data(0xF0);
    spi_write_data(0x06);
    spi_write_data(0x0F);
    spi_write_data(0x05);
    spi_write_data(0x04);
    spi_write_data(0x20);
    spi_write_data(0x37);
    spi_write_data(0x33);
    spi_write_data(0x4C);
    spi_write_data(0x37);
    spi_write_data(0x13);
    spi_write_data(0x14);
    spi_write_data(0x2B);
    spi_write_data(0x31);
    spi_write_command(0xE1);
    spi_write_data(0xF0);
    spi_write_data(0x11);
    spi_write_data(0x1B);
    spi_write_data(0x11);
    spi_write_data(0x0F);
    spi_write_data(0x0A);
    spi_write_data(0x37);
    spi_write_data(0x43);
    spi_write_data(0x4C);
    spi_write_data(0x37);
    spi_write_data(0x13);
    spi_write_data(0x13);
    spi_write_data(0x2C);
    spi_write_data(0x32);
    spi_write_command(0xF0);
    spi_write_data(0x3C);
    spi_write_command(0xF0);
    spi_write_data(0x69);
    spi_write_command(0x35);
    spi_write_data(0x00);
    spi_write_command(TFT_SLPOUT);
    sleep_ms(120); 			   //ms
    spi_write_command(TFT_DISPON);
    sleep_ms(20);
    spi_write_command(TFT_INVON);
    spi_write_command(0x2A);
    spi_write_data(0x00);
    spi_write_data(0x00);
    spi_write_data(0x01);
    spi_write_data(0x3F);
    spi_write_command(0x2B);
    spi_write_data(0x00);
    spi_write_data(0x00);
    spi_write_data(0x01);
    spi_write_data(0x3F);
    spi_write_command(0x2C);
#else
    spi_write_command(0xE0); // Positive Gamma Control
    spi_write_data(0x00);
    spi_write_data(0x03);
    spi_write_data(0x09);
    spi_write_data(0x08);
    spi_write_data(0x16);
    spi_write_data(0x0A);
    spi_write_data(0x3F);
    spi_write_data(0x78);
    spi_write_data(0x4C);
    spi_write_data(0x09);
    spi_write_data(0x0A);
    spi_write_data(0x08);
    spi_write_data(0x16);
    spi_write_data(0x1A);
    spi_write_data(0x0F);

    spi_write_command(0XE1); // Negative Gamma Control
    spi_write_data(0x00);
    spi_write_data(0x16);
    spi_write_data(0x19);
    spi_write_data(0x03);
    spi_write_data(0x0F);
    spi_write_data(0x05);
    spi_write_data(0x32);
    spi_write_data(0x45);
    spi_write_data(0x46);
    spi_write_data(0x04);
    spi_write_data(0x0E);
    spi_write_data(0x0D);
    spi_write_data(0x35);
    spi_write_data(0x37);
    spi_write_data(0x0F);

    spi_write_command(0XC0); // Power Control 1
    spi_write_data(0x17);
    spi_write_data(0x15);

    spi_write_command(0xC1); // Power Control 2
    spi_write_data(0x41);

    spi_write_command(0xC5); // VCOM Control
    spi_write_data(0x00);
    spi_write_data(0x12);
    spi_write_data(0x80);

    spi_write_command(TFT_MADCTL); // Memory Access Control
    spi_write_data(0x48); // MX, BGR

    spi_write_command(0x3A); // Pixel Interface Format
    spi_write_data(0x66); // 18 bit colour for SPI

    spi_write_command(0xB0); // Interface Mode Control
    spi_write_data(0x00);

    spi_write_command(0xB1); // Frame Rate Control
    spi_write_data(0xA0);

    spi_write_command(TFT_INVON);

    spi_write_command(0xB4); // Display Inversion Control
    spi_write_data(0x02);

    spi_write_command(0xB6); // Display Function Control
    spi_write_data(0x02);
    spi_write_data(0x02);
    spi_write_data(0x3B);

    spi_write_command(0xB7); // Entry Mode Set
    spi_write_data(0xC6);
    spi_write_command(0xE9);
    spi_write_data(0x00);

    spi_write_command(0xF7); // Adjust Control 3
    spi_write_data(0xA9);
    spi_write_data(0x51);
    spi_write_data(0x2C);
    spi_write_data(0x82);

    spi_write_command(TFT_SLPOUT); //Exit Sleep
    sleep_ms(120);

    spi_write_command(TFT_DISPON); //Display on
    sleep_ms(120);

    spi_write_command(TFT_MADCTL);
    spi_write_cd(ILI9341_MEMCONTROL, 1, ILI9341_Portrait);
#endif
    setScrollArea(0,0);
#endif
}

// The display needs CS to stay high for at least 40 ns, or it can miss what comes
// next. The compiler can make the code around this faster than that.
void lcd_spi_raise_cs(void) {
    gpio_put(Pico_LCD_CS, 1);
    busy_wait_at_least_cycles(32);
}

void lcd_spi_lower_cs(void) {

    gpio_put(Pico_LCD_CS, 0);

}

void spi_write_data(unsigned char data) {
    gpio_put(Pico_LCD_DC, 1);
    lcd_spi_lower_cs();
    HWSendSPI(&data, 1);
    lcd_spi_raise_cs();
}

void spi_write_data24(uint32_t data) {
    uint8_t data_array[3];
    data_array[0] = data >> 16;
    data_array[1] = (data >> 8) & 0xFF;
    data_array[2] = data & 0xFF;


    gpio_put(Pico_LCD_DC, 1); // Data mode
    gpio_put(Pico_LCD_CS, 0);
    spi_write_blocking(Pico_LCD_SPI_MOD, data_array, 3);
    lcd_spi_raise_cs();
}

void spi_write_command(unsigned char data) {
    gpio_put(Pico_LCD_DC, 0);
    gpio_put(Pico_LCD_CS, 0);

    spi_write_blocking(Pico_LCD_SPI_MOD, &data, 1);

    lcd_spi_raise_cs();
}

void spi_write_cd(unsigned char command, int data, ...) {
    int i;
    va_list ap;
    va_start(ap, data);
    spi_write_command(command);
    for (i = 0; i < data; i++) spi_write_data((char) va_arg(ap, int));
    va_end(ap);
}

void lcd_spi_init() {
    // 初始化 GPIO
    gpio_init(Pico_LCD_SCK);
    gpio_init(Pico_LCD_TX);
    gpio_init(Pico_LCD_RX);
    gpio_init(Pico_LCD_CS);
    gpio_init(Pico_LCD_DC);
    gpio_init(Pico_LCD_RST);

    gpio_set_dir(Pico_LCD_SCK, GPIO_OUT);
    gpio_set_dir(Pico_LCD_TX, GPIO_OUT);
    //gpio_set_dir(Pico_LCD_RX, GPIO_IN);
    gpio_set_dir(Pico_LCD_CS, GPIO_OUT);
    gpio_set_dir(Pico_LCD_DC, GPIO_OUT);
    gpio_set_dir(Pico_LCD_RST, GPIO_OUT);

    // 初始化 SPI
    spi_init(Pico_LCD_SPI_MOD, LCD_SPI_SPEED);
    gpio_set_function(Pico_LCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(Pico_LCD_TX, GPIO_FUNC_SPI);
    gpio_set_function(Pico_LCD_RX, GPIO_FUNC_SPI);
    gpio_set_input_hysteresis_enabled(Pico_LCD_RX, true);

    gpio_put(Pico_LCD_CS, 1);
    gpio_put(Pico_LCD_RST, 1);
}

void setBacklight(int level){//STM32: i2c reg is REG_ID_BKL(0x05)
    //level is 0-100%
    level*=255;
    level/=100;
    I2C_Send_RegData(I2C_KBD_ADDR,0x05,(uint8_t)level);
}

void lcd_init() {

    lcd_spi_init();
    pico_lcd_init();
    init_fonts();
    SetFont(0x01);
    gui_fcolour = GREEN;
    gui_bcolour = BLACK;
    for (int n = 0; n < NUM_DEV_TTY_LCD; n++) {
        scr = &screens[n];
        term_reset(&term_fonts[0]);
    }
    scr = shown;

}
