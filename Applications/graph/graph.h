/*
 * graph.h - drawing on the screen of the PicoCalc
 *
 * The picture is in the memory of the program: 16 colours of your choice, up to 320 by
 * 320. Nothing is seen before g_show(), which sends only what has changed. 0,0 is the
 * left top corner. What is outside the picture is left out. Over ssh it is the display
 * of the PicoCalc too.
 */
#ifndef GRAPH_H
#define GRAPH_H

#define G_SET 0			/* how to draw: just the colour, */
#define G_OR 1			/* or put together with what is there, */
#define G_AND 2
#define G_XOR 3
#define G_INVERT 4		/* or the opposite of what is there */

int g_open(int w, int h);	/* 0, or -1: no such screen, or no memory */
void g_close(void);		/* the text comes back */
int g_show(void);		/* 0: done, 1: the other screen is on show, -1: error */
void g_clear(int colour);
void g_palette(int colour, int red, int green, int blue);	/* 0 to 255 */
void g_colour(int colour);	/* 0 to 15, for all below. At first 15, white */
void g_action(int action);
void g_window(int x1, int y1, int x2, int y2);	/* draw only in here */

void g_plot(int x, int y);
int g_point(int x, int y);	/* the colour there, or -1 */
void g_line(int x1, int y1, int x2, int y2);
void g_box(int x, int y, int w, int h);
void g_fillbox(int x, int y, int w, int h);
void g_triangle(int x1, int y1, int x2, int y2, int x3, int y3);	/* filled */
void g_circle(int x, int y, int r);
void g_disc(int x, int y, int r);
void g_ellipse(int x, int y, int a, int b, int filled);
void g_fill(int x, int y);	/* all that has the colour of x,y and touches it */
void g_text(int x, int y, const char *s);	/* letters of 8 by 8 */
void g_letter(int x, int y, const unsigned char *rows, int w, int h, int back);
void g_copy(int x, int y, int w, int h, int to_x, int to_y);

/* A note, as SOUND of BBC BASIC, also without a picture. channel: 1 to 3, or 0 for noise.
 * loud: 0 to 15. pitch: 0 to 255, 4 for a semitone, 53 is the C in the middle. length: in
 * 1/20 s. Up to 5 wait on each channel, with more it is -1 and nothing is done */
int g_note(int channel, int loud, int pitch, int length);
void g_quiet(void);
#endif
