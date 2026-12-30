/*
 * bbcgraph.c - the graphics of BBC BASIC on the screen of the PicoCalc
 *
 * New for FUZIX, not from BBCSDL. The licence is that of BBC BASIC, see LICENSE; the
 * drawing itself is in Applications/graph.
 *
 * MODE 0 to 6 are the size they always had: 1280 by 1024 units, and here 4 units are
 * one pixel. MODE 8 is the whole screen, 1280 by 1280. MODE 7 is the text screen of the
 * PicoCalc, as is no MODE at all. The first graphics statement changes to MODE 8.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "bbccon.h"
#include "../../../Kernel/platform/platform-rpipico/pico_ioctl.h"
#include "../../graph/graph.h"
#include "../../graph/graph_in.h"

#define SHOW_MS 40			/* the screen is brought up to date this often */

extern void error (int, const char *) ;
extern unsigned int GetTicks (void) ;

int gfx_on ;				/* a picture is on the screen */
static struct
{
	short w, h, colours, cw, ch ;	/* pixels, and of each letter */
	char wide ;
} mode, modes[] =
{
	{320, 256,  2, 4, 8, 0}, {320, 256,  4, 8, 8, 0}, {160, 256, 16, 8, 8, 1}, {320, 256,  2, 4, 8, 0},
	{320, 256,  2, 8, 8, 0}, {160, 256,  4, 8, 8, 1}, {320, 256,  2, 8, 8, 0}, {0}, {320, 320, 16, 8, 8, 0}
} ;
static unsigned int shown_at ;
static int col, row, left, right, top, bottom ;		/* the text window, in letters */
static int fore, back ;					/* the colours of text */
static int gfore, gback, gact, gbact ;			/* and of graphics */
static int ox, oy, px[3], py[3] ;			/* the origin, and the last points */
static int at_point, cursor_on = 1, cursor_shown ;
static unsigned char (*own)[8] ;			/* letters that were defined: 128 to 255 */
static unsigned char *own32 ;				/* the others, if one of them was */

static int real (int c) ;
static int xpix (int x) { return (x + ox) >> (2 + mode.wide) ; }
static int ypix (int y) { return mode.h - 1 - ((y + oy) >> 2) ; }

/* The text cursor: a line below the letter */
static void cursor (int on)
{
	int a = g_.action, c = g_.colour, x1 = g_.x1, y1 = g_.y1, x2 = g_.x2, y2 = g_.y2 ;

	if ((on == cursor_shown) || (on && !cursor_on) || !gfx_on)
		return ;
	cursor_shown = on ;
	g_window (0, 0, 319, 319) ;
	g_action (G_INVERT) ;
	g_fillbox ((col > right ? right : col) * mode.cw, row * mode.ch + mode.ch - 2, mode.cw, 2) ;
	g_window (x1, y1, x2, y2) ;
	g_action (a) ;
	g_colour (c) ;
}

/* Bring the screen up to date. idle: BASIC waits now, else only now and then */
void gfx_show (int idle)
{
	unsigned int now ;

	if (!gfx_on)
		return ;
	if (reflag)
		return ;			/* *REFRESH OFF */
	if (idle)
		cursor (1) ;
	if (!g_.changed && !g_.again && (g_.fd == 1))
		return ;
	now = GetTicks () ;
	if (!idle && (now - shown_at < SHOW_MS))
		return ;
	g_show () ;
	shown_at = GetTicks () ;		/* a full screen takes 100 ms: so BASIC gets on */
}

/* *REFRESH */
void gfx_refresh (void)
{
	if (gfx_on)
		g_show () ;
}

void gfx_close (void)
{
	if (!gfx_on)
		return ;
	g_close () ;
	gfx_on = 0 ;
	modeno = 7 ;
}

static void windows (void)
{
	left = top = col = row = ox = oy = 0 ;
	right = mode.w / mode.cw - 1 ;
	bottom = mode.h / mode.ch - 1 ;
	px[0] = px[1] = px[2] = 0 ;
	py[0] = py[1] = py[2] = mode.h - 1 ;
	g_window (0, 0, mode.w - 1, mode.h - 1) ;
}

static void colours (void)
{
	/* Which of the 16 the modes with fewer begin with */
	static const unsigned char two[] = {0, 15}, four[] = {0, 9, 11, 15} ;
	int i, c ;

	for (i = 0; i < 16; i++)
	    {
		c = mode.colours == 2 ? two[i & 1] : mode.colours == 4 ? four[i & 3] : i ;
		g_palette (i, c == 8 ? 85 : c & 1 ? (c & 8 ? 255 : 170) : 0, c == 8 ? 85 : c & 2 ? (c & 8 ? 255 : 170) : 0,
			c == 8 ? 85 : c & 4 ? (c & 8 ? 255 : 170) : 0) ;
	    }
	fore = gfore = mode.colours == 16 ? 15 : mode.colours - 1 ;
	back = gback = gact = gbact = 0 ;
}

static int start (int n)
{
	if ((n < 0) || (n > 8) || (n == 7) || g_open2 (modes[n].w, modes[n].h, modes[n].wide))
		return 0 ;
	mode = modes[n] ;
	gfx_on = 1 ;
	modeno = n ;
	cursor_shown = at_point = 0 ;
	cursor_on = 1 ;
	colours () ;
	windows () ;
	return 1 ;
}

void gfx_need (void)
{
	if (gfx_on)
		return ;
	fflush (stdout) ;
	if (!start (8))
		error (255, errno == ENOMEM ? "No memory for the picture: bbcbasic -m 32" :
			"No graphics here: only on a PicoCalc, over ssh as root") ;
}

/* Four or fewer colours: only so many count */
static int real (int c) { return c & (mode.colours - 1) ; }

static void use (int how)
{
	/* 1: foreground, 2: the opposite, 3: background */
	int action = how == 2 ? G_INVERT : how == 3 ? gbact : gact ;

	g_colour (how == 3 ? gback : gfore) ;
	if (action == G_INVERT)		/* only to colours that this mode has */
	    {
		action = G_XOR ;
		g_colour (mode.colours - 1) ;
	    }
	else if (action == 5)		/* leaves all as it is */
	    {
		action = G_XOR ;
		g_colour (0) ;
	    }
	g_action (action) ;
}

static const unsigned char *shape (int c)
{
	if ((c >= 128) && own)
		return own[c - 128] ;
	if (c >= 128)
		return NULL ;
	if (own32)
		return own32 + 8 * (c - 32) ;
	return g_font8 + 8 * (c - 32) ;
}

static void letter (int c)
{
	static const unsigned char none[8] ;
	unsigned char small[8] ;
	const unsigned char *s = shape (c) ;

	if (s == NULL)
		s = none ;
	if (mode.cw == 4)
	    {
		memset (small, 0, 8) ;
		if (c < 128)
			memcpy (small + 1, g_font4 + 6 * (c - 32), 6) ;
		s = small ;
	    }
	if (at_point)
	    {
		use (1) ;
		g_letter (xpix (px[0]), ypix (py[0]), s, mode.cw, mode.ch, -1) ;
		px[0] += mode.cw << (2 + mode.wide) ;
		return ;
	    }
	g_action (G_SET) ;
	g_colour (fore) ;
	/* Text goes anywhere, not only in the graphics window */
	int x1 = g_.x1, y1 = g_.y1, x2 = g_.x2, y2 = g_.y2 ;
	g_window (0, 0, 319, 319) ;
	g_letter (col * mode.cw, row * mode.ch, s, mode.cw, mode.ch, back) ;
	g_window (x1, y1, x2, y2) ;
}

static void blank (int r1, int r2)
{
	int y ;
	int x1 = g_.x1, y1 = g_.y1, x2 = g_.x2, y2 = g_.y2 ;

	g_window (0, 0, 319, 319) ;
	for (y = r1 * mode.ch; y < (r2 + 1) * mode.ch; y++)
		g_row_colour (left * mode.cw, (right + 1) * mode.cw - 1, y, back) ;
	g_window (x1, y1, x2, y2) ;
}

/* Text window up (or down) by a line */
static void scroll (int up)
{
	int y, n = (bottom - top) * mode.ch, a = top * mode.ch ;
	int from = (left * mode.cw) << mode.wide, to = ((right + 1) * mode.cw) << mode.wide ;

	/* Letters are 4 or 8 wide, so it is always whole bytes */
	if (up)
		for (y = a; y < a + n; y++)
			memcpy (g_.pixels + y * G_STRIDE + from / 2, g_.pixels + (y + mode.ch) * G_STRIDE + from / 2, (to - from) / 2) ;
	else
		for (y = a + n - 1; y >= a; y--)
			memcpy (g_.pixels + (y + mode.ch) * G_STRIDE + from / 2, g_.pixels + y * G_STRIDE + from / 2, (to - from) / 2) ;
	for (y = a; y < a + n + mode.ch; y++)
	    {
		if (from < g_.rows[2 * y])
			g_.rows[2 * y] = from ;
		if (to > g_.rows[2 * y + 1])
			g_.rows[2 * y + 1] = to ;
	    }
	g_.changed = 1 ;
	blank (up ? bottom : top, up ? bottom : top) ;
}

static void down (void)
{
	if (row < bottom)
		row++ ;
	else
		scroll (1) ;
}

/* A line up to a colour, or as long as there is a colour. The ends are kept as points */
static void along (int k, int x, int y)
{
	int l = x, r = x, kind = k & 0xF8, c ;

#define GO(x) (c = g_point (x, y), kind == 104 ? c != gfore : kind == 120 ? c == gfore : kind == 88 ? c != gback : c == gback)
	if ((y < g_.y1) || (y > g_.y2) || (x < g_.x1) || (x > g_.x2))
		return ;
	if (!GO (x))
		return ;
	while ((r < g_.x2) && GO (r + 1))
		r++ ;
	if ((kind == 72) || (kind == 104))
		while ((l > g_.x1) && GO (l - 1))
			l-- ;
#undef GO
	g_span (l, r, y) ;
	px[1] = (l << (2 + mode.wide)) - ox ;
	px[0] = (r << (2 + mode.wide)) - ox ;
	py[1] = py[0] ;
}

static void plot (int k, int x, int y)
{
	int X[3], Y[3], i, how = k & 3, w, h, xy[8] ;

	if (!(k & 4))
	    {
		x += px[0] ;
		y += py[0] ;
	    }
	px[2] = px[1] ; py[2] = py[1] ;
	px[1] = px[0] ; py[1] = py[0] ;
	px[0] = x ; py[0] = y ;
	for (i = 0; i < 3; i++)
	    {
		X[i] = xpix (px[i]) ;
		Y[i] = ypix (py[i]) ;
	    }
	if (!how && ((k & 0xF8) != 184))
		return ;
	use (how) ;
	w = X[0] - X[1] ;
	h = Y[0] - Y[1] ;
	switch (k & 0xF8)
	    {
		case 0: case 8: case 16: case 24: case 32: case 40: case 48: case 56:
			g_lines (X[1], Y[1], X[0], Y[0], ((k & 32) ? 1 : 0) | ((k & 8) ? 2 : 0), k & 16) ;
			break ;
		case 64:
			g_plot (X[0], Y[0]) ;
			break ;
		case 72: case 88: case 104: case 120:
			along (k, X[0], Y[0]) ;
			break ;
		case 80:
			g_triangle (X[0], Y[0], X[1], Y[1], X[2], Y[2]) ;
			break ;
		case 96:
			g_fillbox (w < 0 ? X[0] : X[1], h < 0 ? Y[0] : Y[1], abs (w) + 1, abs (h) + 1) ;
			break ;
		case 112:
			for (i = 0; i < 3; i++)
			    {
				xy[2 * i] = X[2 - i] ;
				xy[2 * i + 1] = Y[2 - i] ;
			    }
			xy[6] = X[0] - X[1] + X[2] ;
			xy[7] = Y[0] - Y[1] + Y[2] ;
			g_shape (xy, 4) ;
			break ;
		case 128:
			g_action (G_SET) ;
			g_flood (X[0], Y[0], gback, 0) ;
			break ;
		case 136:
			g_action (G_SET) ;
			g_flood (X[0], Y[0], gfore, 1) ;
			break ;
		case 144: case 152:
			/* Through the last point. Wide pixels make it an ellipse of them */
			{
			double dx = px[0] - px[1], dy = py[0] - py[1] ;
			extern double sqrt (double) ;
			int r = sqrt (dx * dx + dy * dy) + 0.5 ;

			g_ellipse2 (X[1], Y[1], r >> (2 + mode.wide), r >> 2, 0, (k & 0xF8) == 152) ;
			}
			break ;
		case 160: case 168: case 176:
			g_arc (X[2], Y[2], X[1] - X[2], Y[1] - Y[2], X[0] - X[2], Y[0] - Y[2],
				(k & 0xF8) == 160 ? G_ARC : (k & 0xF8) == 168 ? G_SEGMENT : G_SECTOR) ;
			break ;
		case 184:
			/* The rectangle between the two points before goes to here */
			if (!how)
				break ;
			{
			int sx = X[1] < X[2] ? X[1] : X[2], sy = Y[1] < Y[2] ? Y[1] : Y[2] ;

			w = abs (X[1] - X[2]) + 1 ;
			h = abs (Y[1] - Y[2]) + 1 ;
			g_copy (sx, sy, w, h, X[0], Y[0] - h + 1) ;
			if (how == 1)		/* moved, so what is not covered goes blank */
				for (i = sy; i < sy + h; i++)
				    {
					int in = (i > Y[0] - h) && (i <= Y[0]) ;

					if (!in || (X[0] >= sx + w) || (X[0] + w <= sx))
						g_row_colour (sx, sx + w - 1, i, gback) ;
					else if (X[0] > sx)
						g_row_colour (sx, X[0] - 1, i, gback) ;
					else if (X[0] < sx)
						g_row_colour (X[0] + w, sx + w - 1, i, gback) ;
				    }
			}
			break ;
		case 192: case 200:
			/* The top can be to the side. ELLIPSE has it right above the last point,
			 * and means that it is not */
			g_ellipse2 (X[2], Y[2], X[1] - X[2], Y[0] - Y[2], X[0] == X[1] ? 0 : X[0] - X[2], (k & 0xF8) == 200) ;
			break ;
	    }
}

static void define (const unsigned char *b)
{
	if ((b[0] >= 128) && !own)
		own = calloc (128, 8) ;
	if ((b[0] < 128) && !own32 && (own32 = malloc (96 * 8)))
		memcpy (own32, g_font8, 96 * 8) ;
	if ((b[0] >= 128) && own)
		memcpy (own[b[0] - 128], b + 1, 8) ;
	else if ((b[0] < 128) && own32)
		memcpy (own32 + 8 * (b[0] - 32), b + 1, 8) ;
}

static void beep (void)
{
	/* Not to the screen, that would end the picture */
	ioctl (g_.fd, PICOIOC_BEEP, (void *)BEEP_ONCE) ;
}

/* WIDTH(a$), in units */
int gfx_width (int n)
{
	gfx_need () ;
	return n * (mode.cw << (2 + mode.wide)) ;
}

static int vdu_picture (int code, int data1, int data2)
{
	int vdu = (code >> 8) & 0xFF, i ;
	unsigned char b[9] ;

	for (i = 0; i < 4; i++)
	    {
		b[i] = data2 >> (8 * i) ;
		b[i + 4] = data1 >> (8 * i) ;
	    }
	b[8] = code ;

	if ((vflags & VDUDIS) && (vdu != 6))
		return gfx_on ;
	if (vdu == 22)
	    {
		fflush (stdout) ;
		if (start (b[8] & 0x7F))
			return 1 ;
		gfx_close () ;
		modeno = b[8] & 0x7F ;
		return 0 ;
	    }
	if ((vdu == 23) && (b[0] >= 32))
	    {
		define (b) ;
		return 1 ;
	    }
	if (!gfx_on)
	    {
		if (((vdu < 16) && (vdu != 5)) || (vdu == 17) || (vdu == 19) || (vdu >= 20 && vdu != 24 && vdu != 25 && vdu != 29))
			return 0 ;
		gfx_need () ;
	    }
	cursor (0) ;

	switch (vdu)
	    {
		case 4: at_point = 0 ; break ;
		case 5: at_point = 1 ; break ;
		case 6: vflags &= ~VDUDIS ; break ;
		case 7:
			beep () ;
			break ;
		case 8:
			if (at_point)
				px[0] -= mode.cw << (2 + mode.wide) ;
			else if (col > left)
				col-- ;
			else
			    {
				col = right ;
				if (row > top)
					row-- ;
				else
					scroll (0) ;
			    }
			break ;
		case 9:
			if (at_point)
				px[0] += mode.cw << (2 + mode.wide) ;
			else if (++col > right)
			    {
				col = left ;
				down () ;
			    }
			break ;
		case 10:
			if (at_point)
				py[0] -= mode.ch << 2 ;
			else
				down () ;
			break ;
		case 11:
			if (at_point)
				py[0] += mode.ch << 2 ;
			else if (row > top)
				row-- ;
			else
				scroll (0) ;
			break ;
		case 12:
			if (!at_point)
			    {
				blank (top, bottom) ;
				col = left ;
				row = top ;
				break ;
			    }
			/* fall through */
		case 16:
			g_colour (gback) ;
			g_action (gbact) ;
			g_fillbox (g_.x1, g_.y1, g_.x2 - g_.x1 + 1, g_.y2 - g_.y1 + 1) ;
			break ;
		case 13:
			if (at_point)
				px[0] = (g_.x1 << (2 + mode.wide)) - ox ;
			else
				col = left ;
			break ;
		case 17:
			if (b[8] & 0x80)
				back = real (b[8]) ;
			else
				fore = real (b[8]) ;
			break ;
		case 18:
			if (b[8] & 0x80)
			    {
				gback = real (b[8]) ;
				gbact = b[7] ;
			    }
			else
			    {
				gfore = real (b[8]) ;
				gact = b[7] ;
			    }
			break ;
		case 19:
			i = b[5] ;
			if (i < 16)
				g_palette (real (b[4]), i == 8 ? 85 : i & 1 ? (i & 8 ? 255 : 170) : 0, i == 8 ? 85 : i & 2 ? (i & 8 ? 255 : 170) : 0,
					i == 8 ? 85 : i & 4 ? (i & 8 ? 255 : 170) : 0) ;
			else
				g_palette (real (b[4]), b[6], b[7], b[8]) ;
			/* Colours with the same number are the same */
			for (i = mode.colours; i < 16; i++)
				memcpy (g_.palette + 3 * i, g_.palette + 3 * real (i), 3) ;
			break ;
		case 20: colours () ; break ;
		case 21: vflags |= VDUDIS ; break ;
		case 23:
			if (b[0] == 1)
				cursor_on = b[1] != 0 ;
			break ;
		case 24:
			i = mode.h - 1 ;
			g_window (xpix ((short)(b[1] | b[2] << 8)), ypix ((short)(b[7] | b[8] << 8)),
				xpix ((short)(b[5] | b[6] << 8)), ypix ((short)(b[3] | b[4] << 8))) ;
			break ;
		case 25:
			plot (b[4], (short)(b[5] | b[6] << 8), (short)(b[7] | b[8] << 8)) ;
			break ;
		case 26: windows () ; break ;
		case 28:
			if ((b[5] > b[7]) || (b[8] > b[6]) || (b[7] >= mode.w / mode.cw) || (b[6] >= mode.h / mode.ch))
				break ;
			left = b[5] ; bottom = b[6] ; right = b[7] ; top = b[8] ;
			if ((col < left) || (col > right) || (row < top) || (row > bottom))
			    {
				col = left ;
				row = top ;
			    }
			break ;
		case 29:
			ox = (short)(b[5] | b[6] << 8) ;
			oy = (short)(b[7] | b[8] << 8) ;
			break ;
		case 30: col = left ; row = top ; break ;
		case 31:
			if ((left + b[7] <= right) && (top + b[8] <= bottom))
			    {
				col = left + b[7] ;
				row = top + b[8] ;
			    }
			break ;
		case 127:
			vdu_picture (0x0800, 0, 0) ;
			if (at_point)
			    {
				use (3) ;
				g_fillbox (xpix (px[0]), ypix (py[0]), mode.cw, mode.ch) ;
			    }
			else
				letter (32) ;
			break ;
		case 27:
			vdu = b[8] ;
			/* fall through */
		default:
			if (vdu < 32)
				break ;
			if (at_point)
			    {
				letter (vdu) ;
				break ;
			    }
			if (col > right)
			    {
				col = left ;
				down () ;
			    }
			letter (vdu) ;
			if ((++col > right) && !(cmcflg & 1))
			    {
				col = left ;
				down () ;
			    }
	    }
	gfx_show (0) ;
	return 1 ;
}

/* A code with all that belongs to it. Returns 0 if it is for the text screen. Over ssh
 * the picture is not where one types, so there text is for both */
int gfx_vdu (int code, int data1, int data2)
{
	int vdu = (code >> 8) & 0xFF ;

	if (!vdu_picture (code, data1, data2))
		return 0 ;
	if (!gfx_on || (g_.fd == 1) || at_point || (vflags & VDUDIS))
		return 1 ;
	if ((vdu >= 32) || ((vdu >= 8) && (vdu <= 13)) || (vdu == 17) || (vdu == 20) || (vdu == 27) || (vdu == 30) || (vdu == 31))
		return 0 ;
	return !((vdu == 23) && ((data2 & 0xFF) == 1)) ;
}

int gfx_cursor (int *x, int *y)
{
	if (!gfx_on)
		return 0 ;
	if (x)
		*x = col - left ;
	if (y)
		*y = row - top ;
	return 1 ;
}

/* POINT and TINT */
int gfx_point (int x, int y, int rgb)
{
	int c ;

	gfx_need () ;
	c = g_point (xpix (x), ypix (y)) ;
	if ((c < 0) || !rgb)
		return c ;
	return g_.palette[3 * c] | g_.palette[3 * c + 1] << 8 | g_.palette[3 * c + 2] << 16 ;
}

/* GET$(x,y): which letter is there, or -1 */
int gfx_letter (int x, int y)
{
	int c, i, j, n, bits ;
	const unsigned char *s ;

	gfx_need () ;
	cursor (0) ;
	x = (x + left) * mode.cw ;
	y = (y + top) * mode.ch ;
	if ((x < 0) || (y < 0) || (x + mode.cw > mode.w) || (y + mode.ch > mode.h))
		return -1 ;
	for (c = 32; c < 256; c++)
	    {
		s = shape (c) ;
		if ((s == NULL) || (c == 127))
			continue ;
		for (n = j = 0; j < mode.ch; j++)
		    {
			bits = mode.cw == 8 ? s[j] : (c < 128) && j && (j < 7) ? g_font4[6 * (c - 32) + j - 1] : 0 ;
			for (i = 0; i < mode.cw; i++)
				n += (g_point (x + i, y + j) != back) == ((bits << i & 0x80) != 0) ;
		    }
		if (n == mode.cw * mode.ch)
			return c ;
	    }
	return -1 ;
}
