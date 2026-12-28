/*****************************************************************\
*       BBC BASIC for FUZIX                                       *
*       Copyright (C) R. T. Russell, 2021-2025                    *
*                                                                 *
*       bbccon.c 0.48a of 13-Feb-2025, ALTERED for FUZIX in 2026: *
*       no threads, no signals, memory from brk(), its own main() *
\*****************************************************************/

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <errno.h>
#include "bbccon.h"
#include "../../../Kernel/platform/platform-rpipico/pico_ioctl.h"
#define HISTORY 20   // Number of items in command history
#define ESCTIME 200  // Milliseconds to wait for escape sequence
#define QSIZE 32     // Twice longest expected escape sequence
#define myftell ftell
#define myfseek fseek
#define PLATFORM "FUZIX"
#define WM_TIMER 275


/* FUZIX gives a program 4 kB of stack, above everything else. This is the last of
   what is below it, so the stack can grow into it. build.sh looks if it is. A FN
   takes about 1300 bytes of it, xeq() in bbexec.c looks how much is left. */
char bbc_more_stack[49152] __attribute__((common, aligned(8))) ;

// Program constants:
#define SCREEN_WIDTH  640
#define SCREEN_HEIGHT 500
#define MAX_PATH 260
#define AUDIOLEN 441 * 4

// Global variables (external linkage):

void *userRAM = NULL ;
void *progRAM = NULL ;
void *userTOP = NULL ;
const int bLowercase = 0 ;    // Dummy
const char szVersion[] = "BBC BASIC for "PLATFORM" Console "VERSION ;
const char szNotice[] = "(C) Copyright R. T. Russell, "YEAR ;
char *szLoadDir ;
char *szLibrary ;
char *szUserDir ;
char *szTempDir ;
char *szCmdLine ;
intptr_t MaximumRAM ;
int termcols = 80, termrows = 24 ;
timer_t UserTimerID ;
unsigned int palette[256] ;
void *TTFcache[1] ;

// Array of VDU command lengths:
static int vdulen[] = {
   0,   1,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   1,   2,   5,   0,   0,   1,   9,   8,   5,   0,   1,   4,   4,   0,   2 } ;

// Keycode translation table:
static unsigned char xkey[64] = {
   0, 139, 138, 137, 136,   0, 131,   0, 130,   0,   0,   0,   0,   0,   0,   0,
 145, 146, 147, 148,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0, 134, 135,   0, 132, 133,   0,   0,   0,   0,   0,   0,   0,   0, 149,
   0, 150, 151, 152, 153, 154,   0, 155, 156,   0,   0,   0,   0,   0,   0,   0 } ;

// Declared in bbcans.c:
void oscli (char *) ;
void xeqvdu (int, int, int) ;
char *setup (char *, char *, char *, char, unsigned char *) ;

// Declared in bbmain.c:
void error (int, const char *) ;
void text (const char *) ;	// Output NUL-terminated string
void crlf (void) ;		// Output a newline

// Declared in bbeval.c:
unsigned int rnd (void) ;	// Return a pseudo-random number

// Interpreter entry point:
int basic (void *, void *, void *) ;

// Declared in bbcgraph.c:
extern int gfx_on ;
void gfx_show (int) ;
void gfx_close (void) ;
int gfx_cursor (int *, int *) ;
int gfx_point (int, int, int) ;
int gfx_letter (int, int) ;
int gfx_width (int) ;

// Forward references:
unsigned char osbget (void*, int*) ;
void osbput (void*, unsigned char) ;
void quiet (void) ;

// Dummy functions:
void gfxPrimitivesSetFont(void) { } ;
void gfxPrimitivesGetFont(void) { } ;
void RedefineChar(void) { } ;

// File scope variables:
static unsigned char inputq[QSIZE] ;
static volatile int inpqr = 0, inpqw = 0 ;

// Nothing comes in by itself. Whoever wants a key asks for it, and says how long
// that may take in tenths of a second. How the terminal reads only changes if it must.
static int is_tty, console, nowait = -1 ;

static struct termios raw ;
static int vt52 ; // how the arrow keys come

static void fill (int tenths)
{
	unsigned char b[QSIZE / 2] ;
	int n, i, room ;

	if (inpqr != inpqw)
		return ;
	if (!is_tty)
	    {
		// From a file or another program: only when a key is really wanted
		if (tenths <= 0)
			return ;
		n = read (STDIN_FILENO, b, 1) ;
		if (n <= 0)
		    {
			flags |= KILL ; // the end of it: leave
			return ;
		    }
		if (*b == 0x0A)
			*b = 0x0D ;
	    }
	else
	    {
		if (nowait != (tenths <= 0))
		    {
			// Not with O_NDELAY: the screen is the same open file, and what
			// does not fit at once would be lost
			nowait = (tenths <= 0) ;
			raw.c_cc[VTIME] = !nowait ;
			tcsetattr (STDIN_FILENO, TCSANOW, &raw) ;
		    }
		n = read (STDIN_FILENO, b, sizeof (b)) ;
	    }
	for (i = 0; i < n; i++)
	    {
		room = (inpqw + 1) % QSIZE ;
		if (room == inpqr)
			break ;
		inputq[inpqw] = b[i] ;
		inpqw = room ;
	    }
}

// Get from STDIN queue:
static int getinp (unsigned char *pinp)
{
	unsigned char bl = inpqr ;
	if (bl != inpqw)
	    {
		*pinp = inputq[bl] ;
		inpqr = (bl + 1) % QSIZE ;
		return 1 ;
	    }
	return 0 ;
}

void screensize (void)
{
	struct winsize w ;
	if ((ioctl (STDOUT_FILENO, TIOCGWINSZ, &w) == 0) && w.ws_col && w.ws_row)
	    {
		termcols = w.ws_col ;
		termrows = w.ws_row ;
	    }
}

// Put event into event queue, unless full:
int putevt (heapptr handler, int msg, int wparam, int lparam)
{
	unsigned char bl = evtqw ;
	unsigned char al = bl + 8 ;
	int index = bl >> 2 ;
	if ((al == evtqr) || (eventq == NULL))
		return 0 ;
	eventq[index] = lparam ;
	eventq[index + 1] = msg ;
	eventq[index + 64] = wparam ;
	eventq[index + 65] = handler ;
	evtqw = al ;
	return 1 ;
}

// Get event from event queue, unless empty:
static heapptr getevt (void)
{
	heapptr handler ;
	unsigned char al = evtqr ;
	int index = al >> 2 ;
	flags &= ~ALERT ;
	if ((al == evtqw) || (eventq == NULL))
		return 0 ;
	lParam = eventq[index] ;
	iMsg = eventq[index + 1] ;
	wParam = eventq[index + 64] ;
	handler = eventq[index + 65] ;
	al += 8 ;
	evtqr = al ;
	if (al != evtqw)
		flags |= ALERT ;
	return handler ;
}

// Put keycode to keyboard queue:
static int putkey (char key)
{
	unsigned char bl = kbdqw ;
	unsigned char al = bl + 1 ;
	if ((key == 0x1B) && !(flags & ESCDIS))
	    {
		flags |= ESCFLG ;
		return 0 ;
	    }
	if (al != kbdqr)
	    {
		keybdq[(int) bl] = key ;
		kbdqw = al ;
		return 1 ;
	    }
	return 0 ;
}

// Get keycode (if any) from keyboard queue:
int getkey (unsigned char *pkey)
{
	unsigned char bl = kbdqr ;
	if (bl != kbdqw)
	    {
		*pkey = keybdq[(int) bl] ;
		kbdqr = bl + 1 ;
		return 1 ;
	    }
	return 0 ;
}

// Get millisecond tick count. An older kernel only has steps of 100
unsigned int GetTicks (void)
{
	struct timespec ts ;
	__ktime_t us ;
	if (_time (&us, 2) == 0)
		return (((unsigned long long)us.high << 32) | us.low) / 1000 ;
	clock_gettime (CLOCK_MONOTONIC, &ts) ;
	return (unsigned int)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 ;
}

static int kbchk (void)
{
	fill (0) ;
	return (inpqr != inpqw) ;
}

static unsigned char kbget (void)
{
	unsigned char ch = 0 ;
	getinp (&ch) ;
	return ch ;
}

static int kwait (unsigned int timeout)
{
	unsigned int start = GetTicks () ;
	while ((inpqr == inpqw) && (GetTicks () - start < timeout))
		fill (1) ;
	return (inpqr != inpqw) ;
}

// Returns 1 if the cursor position was read successfully or 0 if it was aborted
// (in which case *px and *py will be unchanged) or if px and py are both NULL.
int stdin_handler (int *px, int *py)
{
	int wait = 0 ; // the cursor is not asked for
	static char report[16] ;
	static char *p = report, *q = report ;
	unsigned char ch ;

	do
	    {
		if (kbchk ())
		    {
			ch = kbget () ;
				
			if (ch == 0x1B)
			    {
				if (p != report)
					q = p ;
				*p++ = 0x1B ;
			    }
			else if (p != report)
			    {
				if (p < report + sizeof(report))
					*p++ = ch ;
				if (vt52 && (p == q + 2))
				    {
					// The keyboard of the PicoCalc: Esc and one letter
					static const char keys[] = "ABCDHNM" ;
					char *k = strchr (keys, ch) ;
					if (ch && k)
					    {
						putkey ("\213\212\211\210\202\203\207"[k - keys]) ;
						p = report ;
						q = report ;
						continue ;
					    }
				    }
				if ((ch >= 'A') && (ch <= '~') && (ch != '[') && (ch != 'O') &&
					((*(q + 1) == '[') || (*(q + 1) == 'O')))
				    {
					p = q ;
					q = report ;
								
					if (ch == 'R')
					    {
						int row = 0, col = 0 ;
						if (sscanf (p, "\033[%d;%dR", &row, &col) == 2)
						    {
							if (px) *px = col - 1 ;
							if (py) *py = row - 1 ;
							return 1 ;
						    }
					    }
					if (ch == '~')
					    {
						int key ;
						if (sscanf (p, "\033[%d~", &key))
							putkey (xkey[key + 32]) ;
					    }
					else
						putkey (xkey[ch - 64]) ;
				    }
			    }
			else
			    {
				putkey (ch) ;
				if (((kbdqr - kbdqw - 1) & 0xFF) < 50)
				    {
					p = report ;
					q = report ;
					wait = 0 ; // abort
				    }
			    }
		    }
		if ((wait || (p != report)) && !kwait (ESCTIME))
		    {
			q = report ;
			while (q < p) putkey (*q++) ;
			p = report ;
			q = report ;
			wait = 0 ; // abort
		    }
	    }
	while (wait || (p != report)) ;
	return 0 ;
}

// Get text cursor (caret) coordinates:
void getcsr(int *px, int *py)
{
	extern int curcol, currow ;
	stdin_handler (NULL, NULL) ;
	if (gfx_cursor (px, py))
		return ;
	if (px != NULL) *px = curcol ;
	if (py != NULL) *py = currow ;
}

// SOUND Channel,Amplitude,Pitch,Duration
// Chan is &HSFC: hold, how many others to start with, flush, and which of the four.
// Only on the PicoCalc itself: elsewhere the call fails and there is no sound.
void sound (short chan, signed char ampl, unsigned char pitch, unsigned char duration)
{
	struct sound s = { SOUND_NOTE, { chan & 3, ampl, pitch, duration,
		(chan & 0xF0 ? SOUND_NOW : 0) | (chan & 0xF000 ? SOUND_HOLD : 0) | SOUND_SYNC ((chan >> 8) & 3) } } ;

	// With five notes waiting it waits for room, as it always did
	while ((ioctl (STDOUT_FILENO, PICOIOC_SOUND, &s) == -1) && (errno == EAGAIN))
	    {
		fflush (stdout) ;
		gfx_show (1) ;
		trap () ;
		usleep (100000) ;
	    }
}

// ENVELOPE N,T,PI1,PI2,PI3,PN1,PN2,PN3,AA,AD,AS,AR,ALA,ALD
void envel (signed char *env)
{
	struct sound s = { SOUND_ENVELOPE } ;

	memcpy (s.a, env, 14) ;
	ioctl (STDOUT_FILENO, PICOIOC_SOUND, &s) ;
}

// Disable sound generation:
void quiet (void)
{
	struct sound s = { SOUND_OFF } ;

	ioctl (STDOUT_FILENO, PICOIOC_SOUND, &s) ;
}

// Get pixel RGB colour:
int vtint (int x, int y)
{
	return gfx_point (x, y, 1) ;
}

// Get current MODE number:
int getmodeno (void)
{
	return modeno ;
}

// Get nearest palette index:
int vpoint (int x, int y)
{
	return gfx_point (x, y, 0) ;
}

int vgetc (int x, int y)
{
	return gfx_letter (x, y) ;
}

int osbyte (int al, int xy)
{
	error (255, "Sorry, not implemented") ;
	return -1 ;
}

void osword (int al, void *xy)
{
	error (255, "Sorry, not implemented") ;
	return ;
}

// Get string width in graphics units:
int widths (unsigned char *s, int l)
{
	return gfx_width (l) ;
}

// ADVAL(n)
int adval (int n)
{
	if (n == -1)
	    	return (kbdqr - kbdqw - 1) & 0xFF ;
	if ((n <= -5) && (n >= -8))
	    {
		// Room for notes on channel 0 to 3
		struct sound s = { SOUND_ROOM, { -5 - n } } ;

		n = ioctl (STDOUT_FILENO, PICOIOC_SOUND, &s) ;
		return n < 0 ? 0 : n ;
	    }
	error (255, "Sorry, not implemented") ;
	return -1 ;
}

// APICALL: whole numbers only
long long apicall_ (long long (*APIfunc) (size_t, size_t, size_t, size_t, size_t, size_t,
			size_t, size_t, size_t, size_t, size_t, size_t), PARM *p)
{
	return APIfunc (p->i[0], p->i[1], p->i[2], p->i[3], p->i[4], p->i[5],
			p->i[6], p->i[7], p->i[8], p->i[9], p->i[10], p->i[11]) ;
}
double fltcall_ (double (*APIfunc) (size_t, size_t, size_t, size_t, size_t, size_t,
			size_t, size_t, size_t, size_t, size_t, size_t), PARM *p)
{
	return APIfunc (p->i[0], p->i[1], p->i[2], p->i[3], p->i[4], p->i[5],
			p->i[6], p->i[7], p->i[8], p->i[9], p->i[10], p->i[11]) ;
}

// Call a function in the context of the GUI thread:
size_t guicall (void *func, PARM *parm)
{
	return apicall_ (func, parm) ;
}

// Check for Escape (if enabled) and kill:
void trap (void)
{
	stdin_handler (NULL, NULL) ;

	if (flags & KILL)
		error (-1, NULL) ; // Quit
	if (flags & ESCFLG)
	    {
		flags &= ~ESCFLG ;
		kbdqr = kbdqw ;
		quiet () ;
		if (exchan)
		    {
			fclose (exchan) ;
			exchan = NULL ;
		    }
		error (17, NULL) ; // 'Escape'
	    }
}

// Test for escape, kill, pause, single-step, flash and alert:
static int tickperiod = 250 ;

heapptr xtrap (void)
{
	static unsigned int shown, rang ;
	unsigned int now ;

	trap () ;
	now = GetTicks () ;
	if (now - shown >= 100)
	    {
		shown = now ;
		fflush (stdout) ;
	    }
	gfx_show (0) ;
	if (timtrp && (now - rang >= (unsigned int)tickperiod))
	    {
		rang = now ;
		putevt (timtrp, WM_TIMER, 0, 0) ;
	    }
	if (flags & ALERT)
		return getevt () ;
	return 0 ;
}

// Report a 'fatal' error:
void faterr (const char *msg)
{
	error (512, "") ;
}

// Read keyboard or F-key expansion:
static int rdkey (unsigned char *pkey)
{
	if (keyptr)
	    {
		*pkey = *keyptr++ ;
		if (*keyptr == 0)
			keyptr = NULL ;
		return 1 ;
	    }

	while (getkey (pkey))
	    {
		int keyno = 0 ;

		if ((*pkey >= 128) && (*pkey < 156))
			keyno = *pkey ^ 144 ;
		if (keyno >= 24)
			keyno -= 12 ;
		if (*pkey == 127)
		    {
			*pkey = 8 ;
			keyno = 24 ;
		    }
		if (keyno)
		    {
			keyptr = *((unsigned char **)keystr + keyno) ;
			if (keyptr)
			    {
				*pkey = *keyptr++ ;
				if (*keyptr == 0)
					keyptr = NULL ;
			    }
		    }
		return 1 ;
	    }
	return 0 ;
}

// Wait a maximum period for a keypress, or test key asynchronously:
int oskey (int wait)
{
	if (wait >= 0)
	    {
		unsigned int start = GetTicks () ;
		fflush (stdout) ;
		while (1)
		    {
			unsigned char key ;
			gfx_show (wait > 0) ;
			trap () ;
			if (rdkey (&key))
				return (int) key ;
			int left = wait * 10 - (int)(GetTicks () - start) ;
			if (left <= 0)
				return -1 ;
			// A read waits a tenth of a second. What is left after that is spent here
			fill (left >= 100) ;
		    }
	    }

	if (wait == -256)
		return 's' ;

	return 0 ;
}

// Wait for keypress:
unsigned char osrdch (void)
{
	unsigned char key ;
	if (exchan)
	{
		if (fread (&key, 1, 1, exchan))
			return key ;
		fclose (exchan) ;
 		exchan = NULL ;
	}

	if (optval >> 4)
		return osbget ((void *)(size_t)(optval >> 4), NULL) ;

	fflush (stdout) ;
	while (!rdkey (&key))
	{
		gfx_show (1) ;
		fill (1) ;
		trap () ;
	}
	return key ;
}

// Output byte to VDU stream:
FILE *vitext ;	// *VI: the program goes there, see bbcvi.c

void oswrch (unsigned char vdu)
{
	unsigned char *pqueue = vduq ;

	if (vitext)
	    {
		putc (vdu, vitext) ;
		return ;
	    }

	if (optval & 0x0F)
	    {
		osbput ((void *)(size_t)(optval & 0x0F), vdu) ;
		return ;
	    }

	if (spchan)
	    {
		if (0 == fwrite (&vdu, 1, 1, spchan))
		    {
			fclose (spchan) ;
			spchan = NULL ;
		    }
	    }

	if (vduq[10] != 0)		// Filling queue ?
	    {
		vduq[9 - vduq[10]] = vdu ;
		vduq[10] -- ;
		if (vduq[10] != 0)
			return ;
		vdu = vduq[9] ;
		if (vdu >= 0x80)
		    {
			xeqvdu (vdu << 8, 0, 0) ;
			int ecx = (vdu >> 4) & 3 ;
			if (ecx == 0) ecx++ ;
			pqueue -= ecx - 9 ;
				for ( ; ecx > 0 ; ecx--)
					xeqvdu (*pqueue++ << 8, 0, 0) ;
			return ;
		    }
	    }
	else if (vdu >= 0x20)
	    {
		if ((vdu >= 0x80) && (vflags & UTF8))
		    {
			char ah = (vdu >> 4) & 3 ;
			if (ah == 0) ah++ ;
			vduq[10] = ah ;	// No. of bytes to follow
			vduq[9] = vdu ;
			return ;
		    }
		xeqvdu (vdu << 8, 0, 0) ;
		return ;
	    }
	else
	    {
		vduq[10] = vdulen[(int) vdu] ;
		vduq[9] = vdu ;
		if (vduq[10] != 0)
			return ;
	    }

// Mapping of VDU queue to UserEvent parameters,
// VDU 23 (defchr) has the most parameter bytes:
//
//          0  ^
// status-> 0  | ev.user.code
//          V  |
//          h  v
//          g  ^
//          f  | ev.user.data1
//          e  |
//          d  v
//          c  ^
//          b  | ev.user.data2
//          a  |
//  vduq->  n  v

	xeqvdu (*(int*)(pqueue + 8) & 0xFFFF, *(int*)(pqueue + 4), *(int*)pqueue) ;
}

// Prepare for outputting an error message:
void reset (void)
{
	vduq[10] = 0 ;	// Flush VDU queue
	keyptr = NULL ;	// Cancel *KEY expansion
	optval = 0 ;	// Cancel I/O redirection
	reflag = 0 ;	// *REFRESH ON
}

// Input and edit a string :
void osline (char *buffer)
{
	static char *history[HISTORY] = {NULL} ;
	static int empty = 0 ;
	int current = empty ;
	char *eol = buffer ;
	char *p = buffer ;
	*buffer = 0x0D ;
	int n ;

	while (1)
	    {
		unsigned char key ;

		key = osrdch () ;
		switch (key)
		    {
			case 0x0A:
			case 0x0D:
				n = (char *) memchr (buffer, 0x0D, 256) - buffer ;
				if (n == 0)
					return ;
				if ((current == (empty + HISTORY - 1) % HISTORY) &&
						(0 == memcmp (buffer, history[current], n)))
					return ;
				history[empty] = malloc (n + 1) ;
				if (history[empty] == NULL)
					return ;
				memcpy (history[empty], buffer, n + 1) ;
				empty = (empty + 1) % HISTORY ;
				if (history[empty])
				    {
					free (history[empty]) ;
					history[empty] = NULL ;
				    }
				return ;

			case 8:
			case 127:
				if (p > buffer)
				    {
					char *q = p ;
					do p-- ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
					oswrch (8) ;
					memmove (p, q, buffer + 256 - q) ;
				    }
				break ;

			case 21:
				while (p > buffer)
				    {
					char *q = p ;
					do p-- ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
					oswrch (8) ;
					memmove (p, q, buffer + 256 - q) ;
				    }
				break ;

			case 130:
				while (p > buffer)
				    {
					oswrch (8) ;
					do p-- ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
				    }
				break ;

			case 131:
				while (*p != 0x0D)
				    {
					oswrch (9) ;
					do p++ ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
				    }
				break ;

			case 134:
				vflags ^= IOFLAG ;
				if (gfx_on)
					break ;
				if (vflags & IOFLAG)
					printf ("\033[1 q") ;
				else
					printf ("\033[3 q\033[7 q") ;
				break ;

			case 135:
				if (*p != 0x0D)
				    {
					char *q = p ;
					do q++ ; while ((vflags & UTF8) && (*(signed char*)q < -64)) ;
					memmove (p, q, buffer + 256 - q) ;
				    }
				break ;

			case 136:
				if (p > buffer)
				    {
					oswrch (8) ;
					do p-- ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
				    }
				break ;

			case 137:
				if (*p != 0x0D)
				    {
					oswrch (9) ;
					do p++ ; while ((vflags & UTF8) && (*(signed char*)p < -64)) ;
				    }
				break ;

			case 138:
			case 139:
				if (key == 138)
					n = (current + 1) % HISTORY ;
				else
					n = (current + HISTORY - 1) % HISTORY ;
				if (history[n])
				    {
					char *s = history[n] ;
					while (*p != 0x0D)
					    {
						oswrch (9) ;
						do p++ ; while ((vflags & UTF8) &&
							(*(signed char*)p < -64)) ;
					    }
					while (p > buffer)
					    {
						oswrch (127) ;
						do p-- ; while ((vflags & UTF8) &&
							 (*(signed char*)p < -64)) ;
				 	   }
					while ((*s != 0x0D) && (p < (buffer + 255)))
					    {
						oswrch (*s) ;
						*p++ = *s++ ;
					    }
					*p = 0x0D ;
					current = n ;
				    }
				break ;

			case 9:
			case 132:
			case 133:
			case 140:
			case 141:
				break ;

			default:
				if (p < (buffer + 255))
				    {
					if (key != 0x0A)
					    {
						oswrch (key) ;
					    }
					if (key >= 32)
					    {
						memmove (p + 1, p, buffer + 255 - p) ;
						*p++ = key ;
						*(buffer + 255) = 0x0D ;
						if ((*p != 0x0D) && (vflags & IOFLAG))
						    {
							char *q = p ;
							do q++ ; while ((vflags & UTF8) &&
								(*(signed char*)q < -64)) ;
							memmove (p, q, buffer + 256 - q) ;
						    }
					    }
				    }
		    }

		if (*p != 0x0D)
		    {
			oswrch (23) ;
			oswrch (1) ;
			for (n = 8 ; n != 0 ; n--)
				oswrch (0) ;
		    }
		n = 0 ;
		while (*p != 0x0D)
		    {
			oswrch (*p++) ;
			n++ ;
		    }
		for (int i = 0; i < (eol - p); i++)
			oswrch (32) ;
		for (int i = 0; i < (eol - p); i++)
			oswrch (8) ;
		eol = p ;
		while (n)
		    {
			if (!(vflags & UTF8) || (*(signed char*)p >= -64))
				oswrch (8) ;
			p-- ;
			n-- ;
		    }
		if (*p != 0x0D)
		    {
			oswrch (23) ;
			oswrch (1) ;
			oswrch (1) ;
			for (n = 7 ; n != 0 ; n--)
				oswrch (0) ;
		    }
	    }
}

// Get TIME
int getime (void)
{
	unsigned int n = GetTicks () ;
	if (n < lastick)
		timoff += 0x19999999 ;
	lastick = n ;
	return n / 10 + timoff ;
}

int getims (void)
{
	char *at ;
	time_t tt ;

	time (&tt) ;
	at = ctime (&tt) ;
	*(int *)(accs + 0) = *(int *)(at + 0) ; // Day-of-week
	*(int *)(accs + 4) = *(int *)(at + 8) ; // Day-of-month
	*(int *)(accs + 7) = *(int *)(at + 4) ; // Month
	*(int *)(accs + 11) = *(int *)(at + 20) ; // Year
	if (*(accs + 4) == ' ') *(accs + 4) = '0' ;
	memcpy (accs + 16, at + 11, 8) ; // Time
	accs[3] = '.' ;
	accs[15] = ',' ;
	return 24 ;
}

// Put TIME
void putime (int n)
{
	lastick = GetTicks () ;
	timoff = n - lastick / 10 ;
}

// Wait for a specified number of centiseconds:
// On some platforms specifying a negative value causes a task switch
void oswait (int cs)
{
	unsigned int start = GetTicks () ;
	if (cs < 0)
	    {
		sleep (0) ;
		return ;
	    }
	cs *= 10 ;
	fflush (stdout) ;
	do
	    {
		int left ;
		trap () ;
		gfx_show (1) ;
		// The kernel sleeps in tenths of a second. The rest is spent here
		left = cs - (int)(GetTicks () - start) ;
		if (left >= 200)
			usleep (100000) ;
	    }
	while ((unsigned int)(GetTicks () - start) < cs) ;
}


// MOUSE x%, y%, b%
void mouse (int *px, int *py, int *pb)
{
	if (px) *px = 0 ;
	if (py) *py = 0 ;
	if (pb) *pb = 0 ;
}

// MOUSE ON [type]
void mouseon (int type)
{
}

// MOUSE OFF
void mouseoff (void)
{
}

// MOUSE TO x%, y%
void mouseto (int x, int y)
{
}

// Get address of an API function:
void *sysadr (char *name)
{
	return NULL ;
}

// Call an emulated OS subroutine (if CALL or USR to an address < 0x10000)
int oscall (int addr)
{
	int al = stavar[1] ;
	void *xy = (void *) ((size_t)stavar[24] | ((size_t)stavar[25] << 8)) ;
	switch (addr)
	    {
		case 0xFFE0: // OSRDCH
			return (int) osrdch () ;

		case 0xFFE3: // OSASCI
			if (al != 0x0D)
			    {
				oswrch (al) ;
				return 0 ;
			    }

		case 0xFFE7: // OSNEWL
			crlf () ;
			return 0 ;

		case 0xFFEE: // OSWRCH
			oswrch (al) ;
			return 0 ;

		case 0xFFF1: // OSWORD
			memcpy (xy + 1, &bbcfont[*(unsigned char*)(xy) << 3], 8) ;
			return 0 ;

		case 0xFFF4: // OSBYTE
			return (vgetc (0x80000000, 0x80000000) << 8) ;

		case 0xFFF7: // OSCLI
			oscli (xy) ;
			return 0 ; 

		default:
			error (8, NULL) ; // 'Address out of range'
	    }
	return 0 ;
}

// Request memory allocation above HIMEM. The program grows, unless malloc() has put
// something behind it.
heapptr oshwm (void *addr, int settop)
{
	static char *end ;

	if (end == NULL)
		end = userTOP ;
	if ((addr < userRAM) || (addr > (userRAM + MaximumRAM)))
		return 0 ;
	if ((char *)addr > end)
	    {
		if ((sbrk (0) != end) || brk ((void *)(((size_t)addr + 1023) & ~1023)))
			return 0 ;
		end = (char *)(((size_t)addr + 1023) & ~1023) ;
	    }
	if (settop && (addr > userTOP))
		userTOP = addr ;
	return (size_t) addr ;
}

// Get a file context from a channel number:
static FILE *lookup (void *chan)
{
	FILE *file = NULL ;

	if ((chan >= (void *)1) && (chan <= (void *)(MAX_PORTS + MAX_FILES)))
		file = (FILE*) filbuf[(size_t)chan] ;
	else
		file = (FILE*) chan ;

	if (file == NULL)
		error (222, "Invalid channel") ;
	return file ;
}

// Load a file into memory:
void osload (char *p, void *addr, unsigned int max)
{
	int n ;
	FILE *file ;
	if (NULL == setup (path, p, ".bbc", '\0', NULL))
		error (253, "Bad string") ;
	file = fopen (path, "rb") ;
	if (file == NULL)
		error (214, "File or path not found") ;
	n = fread (addr, 1, max, file) ;
	fclose (file) ;
	if (n == 0)
		error (189, "Couldn't read from file") ;
}

// Save a file from memory:
void ossave (char *p, void *addr, unsigned int len)
{
	int n ;
	FILE *file ;
	if (NULL == setup (path, p, ".bbc", '\0', NULL))
		error (253, "Bad string") ;
	file = fopen (path, "w+b") ;
	if (file == NULL)
		error (214, "Couldn't create file") ;
	n = fwrite (addr, 1, len, file) ;
	fclose (file) ;
	if (n < len)
		error (189, "Couldn't write to file") ;
}

// Open a file:
void *osopen (int type, char *p)
{
	int chan, first, last ;
	FILE *file ;
	if (setup (path, p, ".bbc", '\0', NULL) == NULL)
		return 0 ;
	if (type == 0)
		file = fopen (path, "rb") ;
	else if (type == 1)
		file = fopen (path, "w+b") ;
	else
		file = fopen (path, "r+b") ;
	if (file == NULL)
		return NULL ;

	if (0 == memcmp (path, "/dev", 4))
	    {
		first = 1 ;
		last = MAX_PORTS ;
	    }
	else
	    {
		first = MAX_PORTS + 1 ;
		last = MAX_PORTS + MAX_FILES ;
	    }

	for (chan = first; chan <= last; chan++)
	    {
		if (filbuf[chan] == 0)
		    {
			filbuf[chan] = file ;
			if (chan > MAX_PORTS)
				*(int *)&fcbtab[chan - MAX_PORTS - 1] = 0 ;
			return (void *)(size_t)chan ;
		    }
	    }
	fclose (file) ;
	error (192, "Too many open files") ;
	return NULL ; // never happens
}

// Read file to 256-byte buffer:
static void readb (FILE *context, unsigned char *buffer, FCB *pfcb)
{
	int amount ;
	if (context == NULL)
		error (222, "Invalid channel") ;
//	if (pfcb->p != pfcb->o) Windows requires fseek to be called ALWAYS
	myfseek (context, (pfcb->p - pfcb->o) & 0xFF, SEEK_CUR) ;
	amount = fread (buffer, 1, 256, context) ;
	pfcb->p = 0 ;
	pfcb->o = amount & 0xFF ;
	pfcb->w = 0 ;
	pfcb->f = (amount != 0) ;
	while (amount < 256)
		buffer[amount++] = 0 ;
	return ;
}

// Write 256-byte buffer to file:
static int writeb (FILE *context, unsigned char *buffer, FCB *pfcb)
{
	int amount ;
	if (pfcb->f >= 0)
	    {
		pfcb->f = 0 ;
		return 0 ;
	    }
	if (context == NULL)
		error (222, "Invalid channel") ;
	if (pfcb->f & 1)
		myfseek (context, pfcb->o ? -pfcb->o : -256, SEEK_CUR) ;
	amount = fwrite (buffer, 1, pfcb->w ? pfcb->w : 256, context) ;
	pfcb->o = amount & 0xFF ;
	pfcb->w = 0 ;
	pfcb->f = 1 ;
	return (amount == 0) ;
}

// Close a single file:
static int closeb (void *chan)
{
	int result ;
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		int index = (size_t) chan - MAX_PORTS - 1 ;
		unsigned char *buffer = (unsigned char *) filbuf[0] + index * 0x100 ;
		FCB *pfcb = &fcbtab[index] ;
		FILE *handle = (FILE *) filbuf[(size_t) chan] ;
		if (writeb (handle, buffer, pfcb))
			return 1 ;
	    }
	result = fclose (lookup (chan)) ;
	if ((chan >= (void *)1) && (chan <= (void *)(MAX_PORTS + MAX_FILES)))
		filbuf[(size_t)chan] = 0 ;
	return result ;
}

// Read a byte:
unsigned char osbget (void *chan, int *peof)
{
	unsigned char byte = 0 ;
	if (peof != NULL)
		*peof = 0 ;
	if (chan <= (void *)MAX_PORTS)
	    {
#ifdef _WIN32
		intptr_t file = _get_osfhandle (fileno (lookup (chan))) ;
		ReadFile ((HANDLE) file, &byte, 1, NULL, NULL) ;
#else
		read (fileno (lookup (chan)), &byte, 1) ;
#endif
		return byte ;
	    }
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		int index = (size_t) chan - MAX_PORTS - 1 ;
		unsigned char *buffer = (unsigned char *) filbuf[0] + index * 0x100 ;
		FCB *pfcb = &fcbtab[index] ;
		if (pfcb->p == pfcb->o)
		    {
			FILE *handle = (FILE *) filbuf[(size_t) chan] ;
			if (writeb (handle, buffer, pfcb))
				error (189, "Couldn't write to file") ;
			readb (handle, buffer, pfcb) ;
			if ((pfcb->f & 1) == 0)
			    {
				if (peof != NULL)
					*peof = 1 ;
				return 0 ;
			    } 
		    }
		return buffer[pfcb->p++] ;
	    }
	if ((0 == fread (&byte, 1, 1, lookup (chan))) && (peof != NULL))
		*peof = 1 ;
	return byte ;
}

// Write a byte:
void osbput (void *chan, unsigned char byte)
{
	if (chan <= (void *) MAX_PORTS)
	    {
		write (fileno (lookup (chan)), &byte, 1) ;
		return ;
	    }
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		int index = (size_t) chan - MAX_PORTS - 1 ;
		unsigned char *buffer = (unsigned char *) filbuf[0] + index * 0x100 ;
		FCB *pfcb = &fcbtab[index] ;
		if (pfcb->p == pfcb->o)
		    {
			FILE *handle = (FILE *) filbuf[(size_t) chan] ;
			if (writeb (handle, buffer, pfcb))
				error (189, "Couldn't write to file") ;
			readb (handle, buffer, pfcb) ;
		    }
		buffer[pfcb->p++] = byte ;
		pfcb->w = pfcb->p ;
		pfcb->f |= 0x80 ;
		return ;
	    }
	if (0 == fwrite (&byte, 1, 1, lookup (chan)))
		error (189, "Couldn't write to file") ;
}

// Get file pointer:
long long getptr (void *chan)
{
	myfseek (lookup (chan), 0, SEEK_CUR) ;
	long long ptr = myftell (lookup (chan)) ;
	if (ptr == -1)
		error (189, "Couldn't read file pointer") ;
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		FCB *pfcb = &fcbtab[(size_t) chan - MAX_PORTS - 1] ;
		if (pfcb->o)
			ptr -= pfcb->o ;
		else if (pfcb->f & 1)
			ptr -= 256 ;
		if (pfcb->p)
			ptr += pfcb->p ;
		else if (pfcb->f & 0x81)
			ptr += 256 ;
	    }
	return ptr ;
}

// Set file pointer:
void setptr (void *chan, long long ptr)
{
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		int index = (size_t) chan - MAX_PORTS - 1 ;
		unsigned char *buffer = (unsigned char *) filbuf[0] + index * 0x100 ;
		FCB *pfcb = &fcbtab[index] ;
		FILE *handle = (FILE *) filbuf[(size_t) chan] ;
		if (writeb (handle, buffer, pfcb))
			error (189, "Couldn't write to file") ;
		*(int *)pfcb = 0 ;
	    }
	if (-1 == myfseek (lookup (chan), ptr, SEEK_SET))
		error (189, "Couldn't set file pointer") ;
}

// Get file size:
long long getext (void *chan)
{
	FILE *file = lookup (chan) ;
	if (chan <= (void *)MAX_PORTS)
	    {
		return 0 ;
	    }
	long long newptr = getptr (chan) ;
	myfseek (file, 0, SEEK_CUR) ;
	long long ptr = myftell (file) ;
	myfseek (file, 0, SEEK_END) ;
	long long size = myftell (file) ;
	if ((ptr == -1) || (size == -1))
		error (189, "Couldn't set file pointer") ;
	myfseek (file, ptr, SEEK_SET) ;
	if (newptr > size)
		return newptr ;
	return size ;
}

// Set file size (if possible):
void setext (void *chan, long long ptr)
{
	error (255, "Sorry, not implemented") ;
}

// Get EOF status:
long long geteof (void *chan)
{
	if ((chan > (void *)MAX_PORTS) && (chan <= (void *)(MAX_PORTS+MAX_FILES)))
	    {
		FCB *pfcb = &fcbtab[(size_t) chan - MAX_PORTS - 1] ;
		if ((pfcb->p != 0) && (pfcb->o == 0) && ((pfcb->f) & 1))
			return 0 ;
	    }
	return -(getptr (chan) >= getext (chan)) ;
}

// Close file (if chan = 0 all open files closed and errors ignored):
void osshut (void *chan)
{
	if (chan == NULL)
	    {
		int chan ;
		for (chan = MAX_PORTS + MAX_FILES; chan > 0; chan--)
		    {
			if (filbuf[chan])
				closeb ((void *)(size_t)chan) ; // ignore errors
		    }
		return ;
	    }
	if (closeb (chan))
		error (189, "Couldn't close file") ;
}

// A program kept as text, as an editor makes it, with or without line numbers
static FILE *textprog ;
extern char *lexan (char *, char *, unsigned char) ;

static int loadtext (void)
{
	unsigned char *to = progRAM, *top = (unsigned char *) userTOP - 2048 ;
	char line[256], *p ;
	unsigned int number ;
	int c, n, where = 0 ;

	do
	    {
		where++ ;
		for (n = 0; ((c = fgetc (textprog)) != EOF) && (c != '\n'); )
			if ((c != '\r') && (n < 250))
				line[n++] = c == '\t' ? ' ' : c ;
		line[n] = 0x0D ;
		line[n + 1] = 0 ;
		if (((c == EOF) && (n == 0)) || ((where == 1) && (line[0] == '#')))
			continue ; // the end, or #!/bin/bbcbasic
		// LIST puts blanks before a number
		for (p = line; *p == ' '; p++) ;
		for (number = 0; (*p >= '0') && (*p <= '9') && (number <= 65535); p++)
			number = number * 10 + *p - '0' ;
		while (*p == ' ') p++ ;
		*lexan (p, buff, 1) = 0 ;
		n = strlen (buff) + 3 ;
		if ((n > 255) || (number > 65535) || (to + n > top))
		    {
			fclose (textprog) ;
			return where ;
		    }
		to[0] = n ;
		to[1] = number ;
		to[2] = number >> 8 ;
		memcpy (to + 3, buff, n - 3) ;
		to += n ;
	    }
	while (c != EOF) ;
	to[0] = 0 ;
	to[1] = to[2] = 0xFF ;
	fclose (textprog) ;
	return 0 ;
}

void SystemIO (int) ;

// Start interpreter:
int entry (void *immediate)
{
	int bad ;

	accs = (char*) userRAM ;		// String accumulator
	buff = (char*) accs + ACCSLEN ;		// Temporary string buffer
	path = (char*) buff + 0x100 ;		// File path
	keystr = (char**) (path + 0x100) ;	// *KEY strings
	keybdq = (char*) keystr + 0x100 ;	// Keyboard queue
	eventq = (void*) keybdq + 0x100 ;	// Event queue
	filbuf[0] = (eventq + 0x200 / 4) ;	// File buffers n.b. pointer arithmetic!!

	farray = 1 ;				// @hfile%() number of dimensions
	fasize = MAX_PORTS + MAX_FILES + 4 ;	// @hfile%() number of elements

	vflags = 0 ;				// The screen of the PicoCalc has no UTF-8

	prand.l = (unsigned int) GetTicks () ;	/// Seed PRNG
	prand.h = (prand.l == 0) ;
	rnd () ;				// Randomise !

	memset (keystr, 0, 256) ;
	xeqvdu (0x1700, 0, 0x1F) ;		// initialise VDU drivers
	spchan = NULL ;
	exchan = NULL ;

	if (immediate == (void *) 1)
	    {
		text (szVersion) ;
		crlf () ;
		text (szNotice) ;
		crlf () ;
	    }

	if (textprog && (bad = loadtext ()))
	    {
		SystemIO (1) ;
		fprintf (stderr, "line %d is too long, or the program too large\n", bad) ;
		return 10 ;
	    }

	return basic (progRAM, userTOP, immediate) ;
}

timer_t StartTimer (int period)
{
	tickperiod = period ;
	return 1 ;
}

void StopTimer (timer_t timerid)
{
}

static struct termios orig_termios ;

void SystemIO (int flag)
{
	struct termios tmp ;
	fflush (stdout) ;
	if (flag)
		gfx_close () ;
	if (!is_tty)
		return ;
	nowait = -1 ;
	if (flag)
		tcsetattr (STDIN_FILENO, TCSADRAIN, &orig_termios) ;
	else
	    {
		tmp = orig_termios ;
		tmp.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON) ;
		tmp.c_oflag &= ~OPOST ;
		tmp.c_cflag |= CS8 ;
		tmp.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG) ;
		tmp.c_cc[VMIN] = 0 ;
		tmp.c_cc[VTIME] = 1 ;
		tcsetattr (STDIN_FILENO, TCSADRAIN, &tmp) ;
		raw = tmp ;
	    }
}

static void stop (int sig)
{
	SystemIO (1) ;
	_exit (1) ;
}

// Is it the way BBC BASIC keeps programs? Returns the end, or NULL
static unsigned char *internal (unsigned char *p, unsigned char *end)
{
	while ((p < end) && *p)
	    {
		p += *p ;
		if ((p > end) || (p[-1] != 0x0D))
			return NULL ;
	    }
	return p < end ? p : NULL ;
}

int main (int argc, char* argv[])
{
	int i, n, code, ram = 96 ;
	char *env, *p, *prog = NULL ;
	void *immediate = NULL ;
	FILE *f ;

	for (i = 1; (i < argc) && (argv[i][0] == '-'); i++)
	    {
		if (!strcmp (argv[i], "-quit"))
			immediate = (void *) -1 ;
		else if (!strcmp (argv[i], "-load"))
			immediate = (void *) 1 ;
		else if (!strcmp (argv[i], "-m") && (i + 1 < argc) && (atoi (argv[i + 1]) >= 16))
			ram = atoi (argv[++i]) ;
		else
		    {
			fputs ("usage: bbcbasic [-m kilobytes] [-load] [-quit] [program [words...]]\n", stderr) ;
			return 1 ;
		    }
	    }
	if (i < argc)
		prog = argv[i] ;

	// Some for files and the history first, then one piece that can grow
	p = malloc (6000) ;
	free (p) ;
	n = (((size_t) sbrk (0) + 255) & ~255) - (size_t) sbrk (0) ;
	sbrk (n) ;
	n = ACCSLEN + 0x1300 + ram * 1024 ;
	userRAM = sbrk (n) ;
	if (userRAM == (void *) -1)
	    {
		fprintf (stderr, "bbcbasic: no %d KB of memory\n", ram) ;
		return 9 ;
	    }
	MaximumRAM = 0x50000 ; // brk() says no long before that
	platform = 1 ;
	modeno = 7 ;
	userTOP = userRAM + n ;
	progRAM = userRAM + PAGE_OFFSET ; // Will be raised if @cmd$ exceeds 255 bytes
	szCmdLine = progRAM - 0x100 ;     // Must be immediately below default progRAM
	szTempDir = szCmdLine - 0x100 ;   // Strings must be allocated on BASIC's heap
	szUserDir = szTempDir - 0x100 ;
	szLibrary = szUserDir - 0x100 ;
	szLoadDir = szLibrary - 0x100 ;
	memset (userRAM, 0, PAGE_OFFSET + 4) ;

	strcpy (szLibrary, "/usr/lib/bbcbasic/") ;
	strcpy (szTempDir, "/tmp/") ;
	env = getenv ("TERM") ;
	vt52 = env && !strcmp (env, "vt52") ;
	env = getenv ("HOME") ;
	if (env && (strlen (env) < 250))
		strcpy (szUserDir, env) ;
	strcat (szUserDir, "/") ;
	if (getcwd (szLoadDir, 250) == NULL)
		strcpy (szLoadDir, "/") ;
	if (szLoadDir[strlen (szLoadDir) - 1] != '/')
		strcat (szLoadDir, "/") ;

	for (n = 0; i < argc; i++)
	    {
		if (n + strlen (argv[i]) > 250)
			break ;
		n += strlen (strcpy (szCmdLine + n, argv[i])) ;
		szCmdLine[n++] = ' ' ;
	    }
	if (n)
		szCmdLine[n - 1] = 0 ;

	if (prog)
	    {
		f = fopen (prog, "rb") ;
		if (f == NULL)
		    {
			perror (prog) ;
			return 10 ;
		    }
		n = fread (progRAM, 1, userTOP - progRAM - 1024, f) ;
		if (internal (progRAM, progRAM + n) == NULL)
		    {
			// Not that, so it is text. entry() does the rest
			memset (progRAM, 0, 4) ;
			fseek (f, 0L, SEEK_SET) ;
			textprog = f ;
		    }
		else
			fclose (f) ;
	    }
	else
		immediate = (void *) 1 ;

	is_tty = (tcgetattr (STDIN_FILENO, &orig_termios) == 0) ;
	SystemIO (0) ;
	signal (SIGTERM, stop) ;
	signal (SIGHUP, stop) ;
	if (isatty (STDOUT_FILENO))
		setvbuf (stdout, NULL, _IOFBF, 512) ;
	if (is_tty && isatty (STDOUT_FILENO))
		printf ("\033[H\033[J") ;

	flags = 0 ;
	code = entry (immediate) ;
	if (is_tty && isatty (STDOUT_FILENO))
		printf ("\033[0m") ;
	SystemIO (1) ;
	exit (code) ;
}
