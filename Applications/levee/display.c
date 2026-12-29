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

#include <string.h>
#include <stdlib.h>
#include <unistd.h>
/* do a gotoXY -- allowing -1 for same row/column */

#if TERMCAP | ST | WINSIZE

#define MAXCOLS 250		/* as in winsize() */

#if TERMCAP
#include "termcap.i"
#endif

#else /*!(TERMCAP | ST | WINSIZE)*/

#define MAXCOLS COLS

#endif

#if WINSIZE
static void screenmoved(void);
#endif

PROC
mvcur(int y, int x)
{
    static char gt[30];

    if (y == -1)
	y = curpos.y;
    else
	curpos.y = y;
    if (y >= LINES)
	y = LINES-1;
    if (x == -1)
	x = curpos.x;
    else
	curpos.x = x;
    if (x >= COLS)
	x = COLS-1;

#if ZTERM
    zgoto(x,y);
#endif

#if ANSI
    {	register char *p = gt;		/* make a ansi gotoXY string */
	*p++ = 033;
	*p++ = '[';
	numtoa(p,1+y); p += strlen(p);
	*p++ = ';';
	numtoa(p,1+x); p += strlen(p);
	*p++ = 'H';
	WRITE_TEXT(1, gt, (p-gt));
    }
#endif

#if VT52
    CM[2] = y+32;
    CM[3] = x+32;
    strput(CM);
#endif

#if TERMCAP
    tgoto(gt,y,x);
    strput(gt);
#endif
}

PROC numtoa(char *str, int num)
{
    int i = 10;			/* I sure hope that str is 10 bytes long... */
    bool neg = (num < 0);

    if (neg)
	num = -num;

    str[--i] = 0;
    do{
	str[--i] = (num%10)+'0';
	num /= 10;
    }while (num > 0);
    if (neg)
	str[--i] = '-';
    moveleft(&str[i], str, 10-i);
}

PROC
printi(int num)
{
    char nb[10];
    register int size;

    numtoa(nb,num);
    size = min(strlen(nb),COLS-curpos.x);
    if (size > 0) {
	zwrite(nb, size);
	curpos.x += size;
    }
}

PROC
println(void)
{
#if WINSIZE
    screenmoved();
#endif
    strput("\n\r");
    curpos.x = 0;
    curpos.y = min(curpos.y+1, LINES-1);
}

/* print a character out in a readable form --
 *    ^<x> for control-<x>
 *    spaces for <tab>
 *    normal for everything else
 */

static char hexdig[] = "0123456789ABCDEF";

int PROC
format(char *out, unsigned c)
/* format: put a displayable version of c into out */
{
    if (c >= ' ' && c < '') {
    	out[0] = c;
    	return 1;
    }
    else if (c == '\t' && !list) {
	register int i;
	int size;

	for (i = size = tabsize - (curpos.x % tabsize);i > 0;)
	    out[--i] = ' ';
	return size;
    }
    else if (c < 128) {
    	out[0] = '^';
    	out[1] = c^64;
    	return 2;
    }
    else {
#if MSDOS
	out[0] = c;
	return 1;
#else
	out[0] = '\\';
	out[1] = hexdig[(c>>4)&017];
	out[2] = hexdig[c&017];
	return 3;
#endif
    }
}

PROC
printch(char c)
{
    register int size;
    char buf[MAXCOLS];

    size = min(format(buf,c),COLS-curpos.x);
    if (size > 0) {
	zwrite(buf, size);
	curpos.x += size;
    }
}

PROC
prints(char *s)
{
    int size,oxp = curpos.x;
    char buf[MAXCOLS+10];	/* the last character can be a tab */
    register int bi = 0;

    while (*s && curpos.x < COLS) {
    	size = format(&buf[bi],*s++);
    	bi += size;
    	curpos.x += size;
    }
    size = min(bi,COLS-oxp);
    if (size > 0)
	zwrite(buf, size);
}

PROC
writeline(int y,int x,int start)
{
    int endd,oxp;
    register int size;
    char buf[MAXCOLS+10];
    register int bi = 0;

    endd = fseekeol(start);
    if (start==0 || core[start-1] == EOL)
	mvcur(y, 0);
    else
	mvcur(y, x);
    oxp = curpos.x;

    while (start < endd && curpos.x < COLS) {
    	size = format(&buf[bi],core[start++]);
    	bi += size;
    	curpos.x += size;
    }
    if (list) {
    	buf[bi++] = '$';
    	curpos.x++;
    }
    size = min(bi,COLS-oxp);
    if (size > 0) {
	zwrite(buf, size);
    }
    if (curpos.x < COLS)
	strput(CE);
}

#if WINSIZE
/* Redraw the line the cursor is on so that column x can be seen, and put the
   cursor there. Its text is s[start] up to s[endd], after a number of blanks. */

PROC
sideways(char *s, int start, int endd, int indent, int x)
{
    char buf[MAXCOLS+10], out[MAXCOLS];
    int col = 0, n = 0, i, size;
    int first = (x < COLS) ? 0 : (x/(COLS/2) - 1) * (COLS/2);

    while ((col < indent || start < endd) && col < first+COLS) {
	if (col < indent) {
	    buf[0] = ' ';
	    size = 1;
	}
	else {
	    curpos.x = col;		/* for the tabs */
	    size = format(buf, s[start++]);
	}
	for (i = 0; i < size; i++, col++)
	    if (col >= first && col < first+COLS)
		out[n++] = buf[i];
    }
    mvcur(-1, 0);
    if (n > 0)
	zwrite(out, n);
    if (n < COLS)
	strput(CE);
    mvcur(-1, x-first);
    curpos.x = x;
    hshift = first;
}
#endif

#if WINSIZE
/*
 * The visual screen, with lines that are too long wrapped onto more rows.
 *
 * paint() works out what every row should show, compares that with what is
 * there, and sends only what has changed. Nothing else draws on these rows:
 * the last row of the screen is for prompts and messages.
 *
 * While text is being inserted the buffer has a gap in it: text up to gap,
 * then the rest from tail to the end of core.
 */

bool painting = NO;		/* line() is putting text on this screen */

static char *shown, *want;	/* what each row shows, and what it should */
static bool stale = YES;	/* something else has drawn on the screen */
static int gap, tail, total;
static int opened;		/* a line is being opened: it needs its own end */
static int blanks, blanksat;	/* indent that isn't in the buffer yet */
static int crow, ccol;		/* where the cursor goes */

static void
screenmoved(void)
{
    stale = YES;
}

/* the whole buffer, with no gap */
PROC
wholeview(void)
{
    gap = tail = total = bufmax;
    opened = blanks = 0;
    blanksat = -1;
}

/* text is being inserted at cp: more of it follows from endd */
PROC
gapview(int cp, int endd, int open, int indent)
{
    gap = cp;
    tail = endd;
    opened = open ? 1 : 0;
    blanks = indent;
    blanksat = cp;
}

static int
textat(int i)
{
    if (i >= gap) {
	i -= gap;
	if (opened && i-- == 0)
	    return EOL;
	i += tail;
    }
    return core[i] & 0xff;
}

static void
setcell(int row, int col, char c)
{
    row += col / COLS;
    if (row >= 0 && row < LINES-1)
	want[row*COLS + col%COLS] = c;
}

/* Lay out the line that starts at p, from this row down if draw is set.
   Returns the rows it takes, and the start of the next line in *next. */
static int
layline(int p, int row, int cur, bool draw, int *next)
{
    char buf[MAXCOLS+10];
    int col = (p == blanksat) ? blanks : 0;
    int i, n, c, rows, currow = 0;

    for (;; p++) {
	c = (p < total) ? textat(p) : EOL;
	if (p == cur) {
	    currow = col / COLS;
	    crow = row + currow;
	    ccol = col % COLS;
	}
	if (c == EOL)
	    break;
	curpos.x = col;			/* for the tabs */
	n = format(buf, c);
	if (draw)
	    for (i = 0; i < n; i++)
		setcell(row, col+i, buf[i]);
	col += n;
    }
    if (list) {
	if (draw)
	    setcell(row, col, '$');
	col++;
    }
    *next = p+1;
    rows = col ? (col-1)/COLS + 1 : 1;
    return max(rows, currow+1);		/* just past a full row? */
}

/* rows taken by the line that starts at p, for the code that moves the window */
int PROC
linerows(int p)
{
    int next;

    wholeview();
    return layline(p, 0, -1, NO, &next);
}

/* start of the line that p is in */
static int
startof(int p)
{
    while (p > 0 && textat(p-1) != EOL)
	p--;
    return p;
}

/* the start of the first line, going back from the one at p, that leaves p's
   line within this many rows */
static int
goback(int p, int cur, int rows)
{
    int next, prev;

    rows -= layline(p, 0, cur, NO, &next);
    while (p > 0) {
	prev = startof(p-1);
	rows -= layline(prev, 0, -1, NO, &next);
	if (rows < 0)
	    break;
	p = prev;
    }
    return p;
}

/* Rows that only have to move are moved by the terminal */
static void
shift(void)
{
    static char seq[] = "\033[M\033[L";
    int h = LINES-1, best = 0, most = 0, k, r, n, i;

    for (k = 4-h; k <= h-4; k++) {	/* up by k rows, or down */
	for (n = r = 0; r < h; r++)
	    if (r+k >= 0 && r+k < h && want[r*COLS] != '~'
			 && memcmp(want+r*COLS, shown+(r+k)*COLS, COLS) == 0)
		n++;
	if (n > most || (n == most && k == 0)) {
	    most = n;
	    best = k;
	}
    }
    if (best == 0 || most < h/3)
	return;
    k = abs(best);
    for (i = 0; i < 2; i++) {		/* take rows out, then put blanks in */
	mvcur((i == 0) == (best > 0) ? 0 : h-k, 0);
	for (n = 0; n < k; n++)
	    zwrite(seq + 3*i, 3);
    }
    if (best > 0) {
	memmove(shown, shown+k*COLS, (h-k)*COLS);
	memset(shown+(h-k)*COLS, ' ', k*COLS);
    }
    else {
	memmove(shown+k*COLS, shown, (h-k)*COLS);
	memset(shown, ' ', k*COLS);
    }
}

/* Two copies of the screen. Without room for them, a screen with fewer lines */
void
screenroom(void)
{
    char *rest;

    free(shown);
    free(want);
    for (;;) {
	shown = malloc((LINES-1)*COLS);
	want = malloc((LINES-1)*COLS);
	rest = malloc(2048);		/* for everything else */
	free(rest);
	if (shown && want && rest)
	    break;
	free(shown);
	free(want);
	shown = want = NULL;
	if (LINES <= 8)
	    break;			/* paint() says so */
	LINES -= 3;
    }
    stale = YES;
}

/* Show the text around cur, and put the cursor there */
PROC
paint(int cur)
{
    int h, size;
    int bol, p, next, row, r, n, skip = 0;
    int first, end, last;
    char *w, *s;

    if (!painting)
	winsize();			/* somebody can have changed the window */
    if (!shown)
	screenroom();
    h = LINES-1;
    size = h*COLS;
    {
	if (!shown || !want) {
	    fixcon();
	    strput("\r\nvi: out of memory\r\n");
	    exit(1);
	}
    }
    if (painting) {
	if (tail >= 0) {
	    gap = cur;
	    total = gap + opened + (SIZE-tail);
	}
    }
    else
	wholeview();

    /* move the window if the cursor's line isn't all in it */
    crow = ccol = 0;
    bol = startof(cur);
    ptop = startof(min(ptop, total));
    if (bol < ptop) {
	for (r = 0, p = bol; p < ptop && r <= dofscroll; p = next)
	    r += layline(p, 0, -1, NO, &next);
	ptop = (r <= dofscroll) ? bol : goback(bol, cur, h/2);
    }
    else {
	for (r = 0, p = ptop; p <= bol; p = next)
	    r += layline(p, 0, cur, NO, &next);
	if (r - h > dofscroll)
	    ptop = goback(bol, cur, h/2);
	else
	    while (r > h && ptop < bol) {
		r -= layline(ptop, 0, -1, NO, &next);
		ptop = next;
	    }
    }
    if (ptop == bol) {			/* one line longer than the screen? */
	layline(bol, 0, cur, NO, &next);
	skip = max(0, crow-h+1);
    }

    memset(want, ' ', size);
    row = -skip;
    p = ptop;
    pend = max(0, total-1);
    while (row < h) {
	if (p >= total && !(painting && p == cur)) {
	    setcell(row++, 0, '~');
	    continue;
	}
	r = layline(p, row, cur, NO, &next);
	if (row+r > h && p != ptop) {	/* no room for all of it */
	    while (row < h)
		setcell(row++, 0, '@');
	    break;
	}
	layline(p, row, cur, YES, &next);
	pend = next-1;
	p = next;
	row += r;
    }

    if (stale)
	memset(shown, 0, size);
    else if (memcmp(shown, want, size) != 0)
	shift();
    stale = NO;
    for (r = 0; r < h; r++) {
	w = want + r*COLS;
	s = shown + r*COLS;
	for (first = 0; first < COLS && w[first] == s[first]; first++)
	    ;
	if (first == COLS)
	    continue;
	for (last = COLS; w[last-1] == s[last-1]; last--)
	    ;
	for (end = COLS; end > 0 && w[end-1] == ' '; end--)
	    ;
	mvcur(r, first);
	n = min(end, last) - first;
	if (n > 0)
	    zwrite(w+first, n);
	if (last > end)			/* the rest of the row is blank */
	    strput(CE);
	memcpy(s, w, COLS);
    }
    mvcur(crow, ccol);
}

/* everything has to be drawn again */

PROC
redisplay(bool flag)
{
    if (flag)
	clrprompt();
    stale = YES;
}
#else

/* redraw && refresh the screen */

PROC
lvrefresh(int y,int x,int start,int endd, bool rest)
{
    int sp;

#if ST
    /* turn the cursor off */
    asm(" clr.l  -(sp)     ");
    asm(" move.w #21,-(sp) ");
    asm(" trap   #14       ");
    asm(" addq.l #6,sp     ");
#endif
    sp = start;
    while (sp <= endd) {
	writeline(y, x, sp);
	sp = 1+fseekeol(sp);
	y++;
	x = 0;
    }
    if (rest && sp >= bufmax)
	while (y<LINES-1) { /* fill screen with ~ */
	    mvcur(y, 0);
	    printch('~'); strput(CE);
	    y++;
	}
#if ST
    /* turn the cursor back on */
    asm(" clr.w  -(sp)     ");
    asm(" move.w #1,-(sp)  ");
    asm(" move.w #21,-(sp) ");
    asm(" trap   #14       ");
    asm(" addq.l #6,sp     ");
#endif
}

/* redraw everything */

PROC
redisplay(bool flag)
{
    if (flag)
	clrprompt();
    lvrefresh(0, 0, ptop, pend, TRUE);
}

PROC
scrollback(int curr)
{
    mvcur(0,0);		/* move to the top line */
    do {
	ptop = bseekeol(ptop-1);
	strput(UpS);
	writeline(0, 0, ptop);
    } while (ptop > curr);
    setend();
}

PROC
scrollforward(int curr)
{
    do {
	writeline(LINES-1, 0, pend+1);
	strput("\n");
	pend = fseekeol(pend+1);
	ptop = fseekeol(ptop)+1;
    } while (pend < curr);
}

/* find if the number of lines between top && bottom is less than dofscroll */

bool PROC
ok_to_scroll(int top, int bottom)
{
    int nl, i;

    nl = dofscroll;
    i = top;
    do
	i += 1 + lvscan(bufmax-i,'=',EOL, &core[i]);
    while (--nl > 0 && i < bottom);
    return(nl>0);
}

#endif /*WINSIZE*/

#if WINSIZE
int statline = 0;	/* the line number on show at the bottom, 0 if there is none */
#endif

PROC
clrprompt(void)
{
#if WINSIZE
    statline = 0;
#endif
    mvcur(LINES-1,0);
    strput(CE);
}

PROC
prompt(bool toot, char *s)
{
    if (toot)
	error();
    clrprompt();
    prints(s);
}
