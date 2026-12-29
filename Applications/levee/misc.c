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
#include "levee.h"
#include "extern.h"

bool PROC
lvgetline(char *str)
{
    int len;
    char flag;

    flag = line(str, 0, COLS-curpos.x, &len);
    str[len] = 0;
    strput(CE);
    return (flag == EOL);
} /* lvgetline */


char PROC
readchar(void)
{
    ch = peekc();		/* get the peeked character */
    needchar = TRUE;		/* force a read on next readchar/peekc */
    if (xerox) {		/* save this character for redo */
	if (rcp >= &rcb[256-1])	/* oops, buffer overflow */
	    error();
	else			/* concat it at the end of rcb^ */
	    *rcp++ = ch;
    }
    return ch;
} /* readchar */


/* look at next input character without actually using it */
char PROC
peekc(void)
{
    if (needchar) {				/* if buffer is empty, */
	if (macro >= 0) {			/* if a macro */
	    lastchar = *mcr[macro].ip;
	    mcr[macro].ip++;
	    if (*mcr[macro].ip == 0) {
		if (--mcr[macro].m_iter > 0)
		    mcr[macro].ip = mcr[macro].mtext;
		else
		    --macro;
	    }
	}
	else				/* else get one from the keyboard */
	    lastchar = getKey();
        needchar = FALSE;
    }
    return lastchar;
} /* peekc */


/* find the amount of leading whitespace between start && limit.
   endd is the last bit of whitespace found.
*/
int PROC
findDLE(int start, int *endd, int limit, int dle)
{
    while ((core[start] == '\t' || core[start] == ' ') && start < limit) {
	if (core[start] == '\t')
	    dle = tabsize * (1+(dle/tabsize));
	else
	    dle++;
	start++;
    }
    *endd = start;
    return dle;
} /* findDLE */


int PROC
skipws(int loc)
{
    while ((core[loc] == '\t' || core[loc] == ' ') && loc <= bufmax)
	loc++;
    return(loc);
} /* skipws */


int PROC
setX(int cp)
{
    int top, xp;

    top = bseekeol(cp);
    xp = 0;
    while (top < cp) {
	switch (cclass(core[top])) {
	    case 0 : xp++; break;
	    case 1 : xp += 2; break;
	    case 2 : xp = tabsize*(1+(xp/tabsize)); break;
	    case 3 : xp += 3; break;
	}
	top++;
    }
    return(xp);
} /* setX */


int PROC
setY(int cp)
{
    int yp, ix;

    ix = ptop;
    yp = -1;
    cp = min(cp,bufmax-1);
    do {
	yp++;
	ix = 1+fseekeol(ix);
    } while (ix <= cp);
    return(yp);
} /* setY */


int PROC
to_line(int cp)
{
    int tdx,line;
    tdx = 0;
    line = 0;
    while (tdx <= cp) {
	tdx = 1+fseekeol(tdx);
	line++;
    }
    return(line);
} /* to_line */


int PROC
to_index(int line)
{
    int cp = 0;
    while (cp < bufmax && line > 1) {
	cp = 1+fseekeol(cp);
	line--;
    }
    return(cp);
} /* to_index */

PROC
void swap(int *a, int *b)
{
    int c;

    c = *a;
    *a = *b;
    *b = c;
} /* swap */


int PROC
#if ST
cclass(int c)
{
    if (c >= ' ' && c < '')
	return 0;
    if (c == '\t' && !list)
	return 2;
    if (c >= 0)
	return 1;
    return 3;
} /* cclass */
#else
cclass(unsigned char c)
{
    if (c == '\t' && !list)
	return 2;
    if (c == '' || c < ' ')
	return 1;
#if MSDOS==0
    if (c & 0x80)
	return 3;
#endif
    return 0;
} /* cclass */
#endif

#if ST
/*
 * wildly machine-dependent code to make a beep
 */
#include <atari\osbind.h>

static char sound[] = {
	0xA8,0x01,0xA9,0x01,0xAA,0x01,0x00,
	0xF8,0x10,0x10,0x10,0x00,0x20,0x03
};

#define SADDR	0xFF8800L

typedef char srdef[4];

static srdef *SOUND = (srdef *)SADDR;

static
beeper(void)
{
    register int i;
    for (i=0; i<sizeof(sound); i++) {
	(*SOUND)[0] = i;
	(*SOUND)[2] = sound[i];
    }
} /* beeper */
#endif /*ST*/


PROC
error()
{
    indirect = FALSE;
    macro = -1;
    if (xerox)
	rcb[0] = 0;
    xerox = FALSE;
#if ST
    Supexec(beeper);
#else
    if (bell)
	strput(BELL);
#endif /*ST*/
} /* error */


/* the dirty work to start up a macro */
PROC insertmacro(char *cmdstr, int count)
{
    if (macro >= NMACROS-1)
	error();
    else if (*cmdstr != 0) {
	macro++;
	mcr[macro].mtext = cmdstr;	/* point at the text */
	mcr[macro].ip = cmdstr;		/* starting index */
	mcr[macro].m_iter = count;	/* # times to do the macro */
    }
} /* insertmacro */


int PROC lookup(char c)
{
    int ix = MAXMACROS;

    while (--ix >= 0 && mbuffer[ix].token != c)
	;
    return ix;
} /* lookup */


PROC
void fixmarkers(int base, int offset)
{
    char c;

    for (c = 0;c<'z'-'`';c++)
	if (contexts[c] > base)
	    if (contexts[c]+offset < base || contexts[c]+offset >= bufmax)
		contexts[c] = -1;
	    else
		contexts[c] += offset;
} /* fixmarkers */


#if WINSIZE
/* The number follows the cursor for as long as it is there */
PROC
void new_stat(void)
{
    if (statline && bufmax > 0 && to_line(curr) != statline)
	wr_stat();
}
#endif

PROC
void wr_stat(void)
{
    clrprompt();
#if WINSIZE
    statline = bufmax > 0 ? to_line(curr) : 0;
#endif
    if (filenm[0] != 0) {
	printch('"');
	prints(filenm);
	prints("\" ");
	if (newfile)
	    prints("<New file> ");
    }
    else
	prints("No file");
    printch(' ');
    if (readonly)
	prints("<readonly> ");
    else if (modified)
	prints("<Modified> ");
    if (bufmax > 0) {
	prints(" line ");
	printi(to_line(curr));
	prints(" -");
	printi((int)((long)(curr*100L)/(long)bufmax));
	prints("%-");
    }
    else
	prints("-empty-");
} /* wr_stat */


#define MAXTABS 64
static int  tabptr,
	    tabstack[MAXTABS],
	    ixp;

PROC
void back_up(char c)
{
    switch (cclass(c)) {
	case 0: ixp--; break;
	case 1: ixp -= 2; break;
	case 2: if (tabptr > 0) ixp = tabstack[--tabptr]; break;
	case 3: ixp -= 3; break;
    }
#if WINSIZE
    if (!painting)
#endif
    mvcur(-1,ixp);
} /* back_up */


/*
 *  put input into buf[] || instring[].
 *  return states are:
 *	0 : backed over beginning
 *    ESC : ended with an ESC
 *    EOL : ended with an '\r'
 */
char PROC
line(char *s, int start, int endd, int *size)
{
    int col0,
	ip;
    char c;
#if WINSIZE
    int row = start,		/* where the text of this line starts */
	oldmode = keymode;

    keymode = (s == core) ? 1 : 2;
    if (s == core)
	while (row > 0 && s[row-1] != EOL)
	    row--;
#endif

    col0 = ixp = curpos.x;
    ip = start;
    tabptr = 0;
    while (1) {
#if WINSIZE
	if (painting) {
	    if (macro < 0)
		paint(ip);
	}
	else if (s == core && (ixp >= COLS || hshift))
	    sideways(s, row, ip, row == start ? col0 : 0, ixp);
#endif
	c = readchar();
	if (c & 0x80)
	    error();
	else if (movemap[c] == INSMACRO)	/* map!ped macro */
	    insertmacro(mbuffer[lookup(c)].m_text, 1);
	else if (c == DW) {
	    while (ip > start && !wc(s[ip-1]))
		back_up(s[--ip]);
	    while (ip > start && wc(s[ip-1]))
		back_up(s[--ip]);
	}
	else if (c == eraseline) {
	    ip = start;
	    tabptr = 0;
	    ixp = col0;
#if WINSIZE
	    if (!painting)
#endif
	    mvcur(-1,ixp);
	}
	/* The PicoCalc sends ^H for backspace, most others over ssh DEL */
	else if (c==erasechar || c==8 || c==127) {
	    if (ip>start)
		back_up(s[--ip]);
	    else {
#if WINSIZE
		keymode = oldmode;
#endif
		*size = 0;
		return(0);
	    }
	}
	else if (c=='\n' || c=='\r' || c==ESC) {
	    *size = (ip-start);
#if WINSIZE
	    if (hshift) {	/* back to the start of the line */
		sideways(s, row, ip, row == start ? col0 : 0, 0);
		mvcur(-1, ixp);
	    }
	    keymode = oldmode;
#endif
            return (c==ESC) ? ESC : EOL;
	}
	else if ((!beautify) || c == TAB || c == 0x16		/* ^V */
			     || (c >= ' ' && c <= '~')) {
	    if (ip < endd && (c != TAB || tabptr < MAXTABS)) {
		if (c == 0x16)
		    c = readchar();
		if (c == TAB && tabptr >= MAXTABS)
		    c = ' ';
		switch (cclass(c)) {
		    case 0 : ixp++; break;
		    case 1 : ixp += 2; break;
		    case 2 :
			tabstack[tabptr++] = ixp;
			ixp = tabsize*(1+(ixp/tabsize));
			break;
		    case 3 : ixp += 3; break;
		}
		s[ip++] = c;
#if WINSIZE
		if (!painting)
#endif
		printch(c);
	    }
	    else
		error();
	}
        else
	    error();
    }
} /* line */


/* move to core[loc] */
PROC
void setpos(int loc)
{
    if (loc < 0)		/* empty file */
	loc = 0;
    lstart = bseekeol(loc);
    lend = fseekeol(loc);
    xp = setX(loc);
    curr = loc;
} /* setpos */


PROC
void resetX(void)
{
    if (deranged) {
	xp = setX(curr);
#if WINSIZE == 0
	mvcur(-1, xp);
#endif
	deranged = FALSE;
    }
} /* resetX */


#if WINSIZE
/* set end of window: the last line that fits on the screen */
PROC
void setend(void)
{
    int next = ptop, rows = LINES-1;

    pend = ptop;
    while (next < bufmax && (rows -= linerows(next)) >= 0) {
	pend = fseekeol(next);
	next = 1+pend;
    }
    if (next == ptop)			/* longer than the screen */
	pend = fseekeol(ptop);
} /* setend */


/* set top of window, so that curr's line ends this many rows down */
int PROC
settop(int lines)
{
    int prev;

    ptop = bseekeol(curr);
    lines -= linerows(ptop);
    while (ptop > 0) {
	prev = bseekeol(ptop-1);
	if ((lines -= linerows(prev)) < 0)
	    break;
	ptop = prev;
    }
    setend();
    return(setY(curr));
} /* settop */
#else
/* set end of window */
PROC
void setend(void)
{
    int bottom, count;

    bottom = ptop;
    count = LINES-1;
    while (bottom < bufmax && count > 0) {
	bottom = 1+fseekeol(bottom);
	count--;
    }
    pend = bottom-1;		/* last char before eol || eof */
} /* setend */


/*  set top of window
 *  return the number of lines actually between curr && ptop.
 */
int PROC
settop(int lines)
{
    int top, yp;

    top = curr;
    yp = -1;
    do {
	yp++;
	top = bseekeol(top) - 1;
	lines--;
    } while (top >= 0 && lines > 0);
    ptop = top+1;			/* tah-dah */
    setend();
    return(yp);
} /* settop */
#endif /*WINSIZE*/
