/*
 * LEVEE, or Captain Video;  A vi clone
 *
 * Copyright (c) 1982-1997 David L Parsons
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms are permitted
 * provided that the above copyright notice and this paragraph are
 * duplicated in all such forms and that any documentation,
 * advertising materials, and other materials related to such
 * distribution and use acknowledge that the software was developed
 * by David L Parsons (orc@pell.chi.il.us).  My name may not be used
 * to endorse or promote products derived from this software without
 * specific prior written permission.  THIS SOFTWARE IS PROVIDED
 * AS IS'' AND WITHOUT ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING,
 * WITHOUT LIMITATION, THE IMPLIED WARRANTIES OF MERCHANTIBILITY AND
 * FITNESS FOR A PARTICULAR PURPOSE.
 */
/*
 * Unix interface for levee
 */
#include "levee.h"
#include "extern.h"
#include <termios.h>
#ifdef GCC
#include <ioctls.h>
#endif
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#if WINSIZE
#include <sys/ioctl.h>
#endif

int
min(int a, int b)
{
    return (a>b) ? b : a;
}

int
max(int a,int b)
{
    return (a<b) ? b : a;
}

strput(char *s)
{
    if (s)
	write(1, s, strlen(s));
}


#ifndef GCC
char *basename(char *s)
{
    register char *p;

    if (p=strrchr(s,'/'))
	return 1+p;
    return s;
}
#endif


#if WINSIZE
static int rows, cols;		/* of the terminal: LINES can be less */

/* Only the part we use may scroll. The cursor ends up at the bottom of it */
static void region(int on)
{
    char n[10];

    if (LINES >= rows)
	return;
    numtoa(n, LINES);
    strput("\033[");
    if (on) {
	strput("1;");
	strput(n);
    }
    strput("r\033[");
    strput(n);
    strput(";1H");
}
#endif

static int ioset = 0;
static struct termios old;

void initcon(void)
{
    struct termios new;

    if (!ioset) {
	tcgetattr(0, &old);	/* preserve current terminal setup */

        erasechar = old.c_cc[VERASE];
        eraseline = old.c_cc[VKILL];

        memcpy(&new, &old, sizeof(new));

	new.c_iflag &= ~(IXOFF|IXANY|ICRNL|INLCR);
	new.c_lflag &= ~(ICANON|ISIG|ECHO);
	new.c_oflag = 0;
	new.c_cc[VMIN] = 1;	/* a program that was killed can have left others */
	new.c_cc[VTIME] = 0;

	tcsetattr(0, TCSANOW, &new);	/* terminal setup for editor */
        ioset=1;
#if WINSIZE
	region(1);
#endif
    }
}

void fixcon(void)
{
    if (ioset) {
#if WINSIZE
	region(0);
#endif
	 tcsetattr(0, TCSANOW, &old);	/* restore original terminal setup */
         ioset = 0;
    }
}

#if WINSIZE
void winsize(void)
{
    struct winsize w;

    if (ioctl(0, TIOCGWINSZ, &w) || w.ws_row < 5 || w.ws_col < 20
			|| (w.ws_row == rows && w.ws_col == cols))
	return;
    if (ioset)
	region(0);
    rows = w.ws_row;
    cols = w.ws_col;
    LINES = min(rows, 100);
    COLS = min(cols, 250);
    screenroom();
    dofscroll = LINES/2;
    if (ioset)
	region(1);
}

/* Wait a moment for the rest of what a cursor key sends */
static int afterEsc(void)
{
    struct termios t;
    unsigned char c;
    int n;

    tcgetattr(0, &t);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 1;
    tcsetattr(0, TCSANOW, &t);
    n = read(0, &c, 1);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
    return (n == 1) ? c : -1;
}
#endif

#if WINSIZE
/* The keys of a PC, over ssh: ESC [ A or ESC O A, and ESC [ 3 ~. k is the [ or the O.
   Gives the letter that the PicoCalc's own keyboard sends after ESC, 0 for a key that
   means nothing here, or -1: no such key, *more is what came behind k (-1: nothing) */
static int pcKey(int k, int *more)
{
    int c, n = 0;

    c = *more = afterEsc();
    if (c == -1 || (k == 'O' && (c == 0 || !strchr("ABCDHF", c))))
	return -1;
    while (c >= '0' && c <= ';') {	/* 1;5A is Ctrl and up */
	if (c <= '9' && n < 100)
	    n = n*10 + c-'0';
	else if (c == ';')
	    n = 100;			/* only the letter counts */
	c = afterEsc();
    }
    if (c == '~')
	switch (n) {
	case 1: case 7: return 'H';
	case 4: case 8: return 'F';
	case 3: return 'M';
	case 5: return 'P';
	case 6: return 'Q';
	}
    return (c > 0 && strchr("ABCDHF", c)) ? c : 0;
}
#endif

int getKey(void)
{
    unsigned char c;
    int n;
#if WINSIZE
    static char keys[] = "ABCDHNMFPQ", cmds[] = "\013\012\014\010|$x$\002\006";
    static char next[3];		/* keys still to hand out, last first */
    static int nnext = 0;
    char *p;
    int k, more;

    if (nnext > 0)
	return next[--nnext];
#endif
    do {
	n = read(0,&c,1);
	if (n == 0 || (n < 0 && errno != EINTR)) {	/* the terminal has gone */
	    fixcon();
	    exit(1);
	}
#if WINSIZE
	if (n == 1 && c == ESC && (k = afterEsc()) != -1) {
	    more = -1;
	    if (k == '[' || k == 'O') {
		int pc = pcKey(k, &more);
		if (pc == 0) {
		    n = 0;
		    continue;
		}
		if (pc > 0)
		    k = pc;
	    }
	    else if (k == 'F' || k == 'P' || k == 'Q')	/* only from a PC, above */
		k |= 0x100;
	    if (k > 0 && k < 0x100 && (p = strchr(keys, k))) {
		c = cmds[p-keys];
		if (keymode == 2) {	/* no use in a prompt */
		    n = 0;
		    continue;
		}
		if (keymode == 1) {	/* stop inserting, move, carry on */
		    next[nnext++] = 'i';
		    next[nnext++] = c;
		    c = ESC;
		}
	    }
	    else {			/* they were typed */
		if (more != -1)
		    next[nnext++] = more;
		next[nnext++] = k;
	    }
	}
#endif
    } while (n != 1 || (c & 0x80));	/* function keys mean nothing here */
    return c;
}
