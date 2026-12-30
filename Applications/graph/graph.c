/*
 * graph.c - drawing on the screen of the PicoCalc, see graph.h
 *
 * Part of FUZIX for the PicoCalc, and under the same licence as its C library: GNU
 * Lesser General Public License, version 2.1, see Library/COPYING.
 */
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "graph.h"
#include "graph_in.h"
#include "font.h"
#ifdef GRAPH_TEST
#include "pico_ioctl.h"
#else
#include "../../Kernel/platform/platform-rpipico/pico_ioctl.h"
#endif

#define FILL_ROOM 1280			/* seeds to fill with, of two numbers each */

struct graph g_;
static unsigned char *room;
const unsigned char *const g_font8 = font8[0], *const g_font4 = font4[0];

static void winch(int n)
{
	g_.again = 1;
	signal(SIGWINCH, winch);
}

/* The black, dark and bright colours of old */
static void first_palette(void)
{
	int i, on;

	for (i = 0; i < 16; i++) {
		on = i < 8 ? 170 : 255;
		g_palette(i, i & 1 ? on : 0, i & 2 ? on : 0, i & 4 ? on : 0);
	}
	g_palette(8, 85, 85, 85);
}

/* The screen that this runs on, or over ssh the one that is on show */
static int find_screen(void)
{
	static const char *const screens[] = { "/dev/tty1", "/dev/tty2" };
	int i, r, fd;

	g_.fd = 1;
	if (ioctl(1, PICOIOC_DRAW, NULL) != -1)
		return 0;
	for (i = 0; i < 2; i++) {
		fd = open(screens[i], O_RDWR | O_NOCTTY);
		if (fd == -1)
			continue;
		r = ioctl(fd, PICOIOC_DRAW, NULL);
		if (r == 0) {
			g_.fd = fd;
			return 0;
		}
		close(fd);
	}
	return -1;
}

int g_open2(int w, int h, int wide)
{
	struct lcd_picture none;

	if (w < 1 || h < 1 || w << wide > 320 || h > 320) {
		errno = EINVAL;
		return -1;
	}
	if (!g_.pixels) {
		if (find_screen())
			return -1;
		/* It is kept when the picture is closed. Something small would take a part
		 * of it otherwise, and then the next picture needs as much again */
		if (!room)
			room = malloc(320 * G_STRIDE + 320 * 4 + FILL_ROOM * 4);
		g_.pixels = room;
		if (!g_.pixels) {
			if (g_.fd != 1)
				close(g_.fd);
			errno = ENOMEM;
			return -1;
		}
		g_.rows = (unsigned short *)(g_.pixels + 320 * G_STRIDE);
		g_.edges = (short *)(g_.rows + 640);
	}
	else if (w << wide < g_.w << g_.wide || h < g_.h) {
		/* Black where the larger one was */
		g_.w = g_.h = 320;
		g_.wide = g_.top = 0;
		memset(g_.pixels, 0, 320 * G_STRIDE);
		g_all();
		if (g_show() == -1)
			return -1;
	}
	g_.w = w;
	g_.h = h;
	g_.wide = wide;
	g_.top = (320 - h) / 2;
	g_.colour = 15;
	g_.action = G_SET;
	first_palette();
	g_window(0, 0, w - 1, h - 1);
	memset(g_.pixels, 0, 320 * G_STRIDE);
	g_.again = 1;
	signal(SIGWINCH, winch);
	return g_show() == -1 ? -1 : 0;
}

int g_open(int w, int h)
{
	return g_open2(w, h, 0);
}

void g_close(void)
{
	if (!g_.pixels)
		return;
	signal(SIGWINCH, SIG_DFL);
	ioctl(g_.fd, PICOIOC_DRAW, NULL);
	if (g_.fd != 1)
		close(g_.fd);
	g_.pixels = NULL;
}

void g_all(void)
{
	int i;

	for (i = 0; i < g_.h; i++) {
		g_.rows[2 * i] = 0;
		g_.rows[2 * i + 1] = g_.w << g_.wide;
	}
	g_.changed = 1;
}

int g_show(void)
{
	struct lcd_picture p;
	int r, n, all;

	if (!g_.pixels)
		return -1;
	p.w = g_.w << g_.wide;
	p.h = g_.h;
	p.x = (320 - p.w) / 2;
	p.y = g_.top;
	p.stride = G_STRIDE;
	p.bits = 4;
	p.pixels = g_.pixels;
	p.palette = g_.palette;
	p.rows = g_.rows;
	/* 2: something else had been on the screen, which is black now. It may be again */
	for (n = 0; n < 3; n++) {
		all = g_.again;
		if (all) {
			g_.again = 0;
			g_all();
		}
		if (!g_.changed && g_.fd == 1)
			return 0;
		r = ioctl(g_.fd, PICOIOC_DRAW, &p);
		if (r == -1)
			return -1;
		if (r != 2 || all)
			break;
		g_.again = 1;
	}
	for (n = 0; n < g_.h; n++) {
		g_.rows[2 * n] = 0xFFFF;
		g_.rows[2 * n + 1] = 0;
	}
	g_.changed = 0;
	return r;
}

void g_palette(int c, int r, int g, int b)
{
	c = (c & 15) * 3;
	g_.palette[c] = r;
	g_.palette[c + 1] = g;
	g_.palette[c + 2] = b;
	if (g_.pixels)
		g_all();
}

void g_colour(int c) { g_.colour = c & 15; }
void g_action(int a) { g_.action = a; }

void g_window(int x1, int y1, int x2, int y2)
{
	g_.x1 = x1 < 0 ? 0 : x1;
	g_.y1 = y1 < 0 ? 0 : y1;
	g_.x2 = x2 >= g_.w ? g_.w - 1 : x2;
	g_.y2 = y2 >= g_.h ? g_.h - 1 : y2;
}

/* x1 to x2 of row y get this colour, by the action. All drawing comes here */
static void span(int x1, int x2, int y, int c, int action)
{
	unsigned char *p, *row;
	int v, and, xor;

	if (y < g_.y1 || y > g_.y2)
		return;
	if (x1 < g_.x1)
		x1 = g_.x1;
	if (x2 > g_.x2)
		x2 = g_.x2;
	if (x1 > x2)
		return;
	x1 <<= g_.wide;
	x2 = (x2 << g_.wide) + g_.wide;
	if (x1 < g_.rows[2 * y])
		g_.rows[2 * y] = x1;
	if (x2 >= g_.rows[2 * y + 1])
		g_.rows[2 * y + 1] = x2 + 1;
	g_.changed = 1;
	row = g_.pixels + y * G_STRIDE;
	c *= 0x11;
	/* Each action keeps some bits and then turns some over */
	switch (action) {
	case G_OR: and = ~c; xor = c; break;
	case G_AND: and = c; xor = 0; break;
	case G_XOR: and = 0xFF; xor = c; break;
	case G_INVERT: and = 0xFF; xor = 0xFF; break;
	default: and = 0; xor = c;
	}
	p = row + (x1 >> 1);
	if (x1 & 1) {
		v = (*p & and) ^ xor;
		*p = (*p & 0xF0) | (v & 0x0F);
		p++;
		x1++;
	}
	if (x1 <= x2 && !(x2 & 1)) {
		v = (row[x2 >> 1] & and) ^ xor;
		row[x2 >> 1] = (row[x2 >> 1] & 0x0F) | (v & 0xF0);
		x2--;
	}
	x2 = (x2 + 1 - x1) >> 1;
	if (x2 > 0 && !and)
		memset(p, xor, x2);
	else
		for (; x2 > 0; x2--, p++)
			*p = (*p & and) ^ xor;
}

void g_span(int x1, int x2, int y)
{
	span(x1, x2, y, g_.colour, g_.action);
}

void g_row_colour(int x1, int x2, int y, int c)
{
	span(x1, x2, y, c, G_SET);
}

void g_plot(int x, int y)
{
	span(x, x, y, g_.colour, g_.action);
}

static int pixel(int x, int y)
{
	x <<= g_.wide;
	return x & 1 ? g_.pixels[y * G_STRIDE + (x >> 1)] & 15 : g_.pixels[y * G_STRIDE + (x >> 1)] >> 4;
}

int g_point(int x, int y)
{
	return x < 0 || y < 0 || x >= g_.w || y >= g_.h ? -1 : pixel(x, y);
}

void g_clear(int c)
{
	int y;

	for (y = g_.y1; y <= g_.y2; y++)
		span(g_.x1, g_.x2, y, c, G_SET);
}

/* All points of a line go to one of these */
static void side(int x, int y, int n)
{
	if (y < 0 || y >= g_.h)
		return;
	if (x < -1)
		x = -1;
	if (x > g_.w)
		x = g_.w;
	if (x < g_.edges[2 * y])
		g_.edges[2 * y] = x;
	if (x > g_.edges[2 * y + 1])
		g_.edges[2 * y + 1] = x;
}

static int skips, dotted, last;

static void dot(int x, int y, int n)
{
	if ((dotted && n & 1) || (skips & 1 && n == 0) || (skips & 2 && n == last))
		return;
	span(x, x, y, g_.colour, g_.action);
}

static void walk(int x1, int y1, int x2, int y2, void (*to)(int, int, int))
{
	int dx = abs(x2 - x1), dy = abs(y2 - y1), sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
	int e = dx - dy, e2, n;

	last = dx > dy ? dx : dy;
	for (n = 0; ; n++) {
		to(x1, y1, n);
		if (n == last)
			break;
		e2 = 2 * e;
		if (e2 > -dy) {
			e -= dy;
			x1 += sx;
		}
		if (e2 < dx) {
			e += dx;
			y1 += sy;
		}
	}
}

/* skip: 1 without the first point, 2 without the last. dots: every other one */
void g_lines(int x1, int y1, int x2, int y2, int skip, int dots)
{
	int t;

	if (y1 == y2 && !dots) {
		/* One piece is a lot quicker */
		if (x1 <= x2)
			g_span(x1 + (skip & 1), x2 - (skip >> 1), y1);
		else
			g_span(x2 + (skip >> 1), x1 - (skip & 1), y1);
		return;
	}
	skips = skip;
	dotted = dots;
	walk(x1, y1, x2, y2, dot);
}

void g_line(int x1, int y1, int x2, int y2)
{
	g_lines(x1, y1, x2, y2, 0, 0);
}

void g_fillbox(int x, int y, int w, int h)
{
	int y2 = y + h - 1;

	if (w <= 0)
		return;
	if (y < g_.y1)
		y = g_.y1;
	if (y2 > g_.y2)
		y2 = g_.y2;
	for (; y <= y2; y++)
		g_span(x, x + w - 1, y);
}

void g_box(int x, int y, int w, int h)
{
	if (w <= 0 || h <= 0)
		return;
	g_fillbox(x, y, w, 1);
	if (h > 1)
		g_fillbox(x, y + h - 1, w, 1);
	if (h > 2) {
		g_fillbox(x, y + 1, 1, h - 2);
		if (w > 1)
			g_fillbox(x + w - 1, y + 1, 1, h - 2);
	}
}

/* n corners, without a bend inwards. Its sides are just where lines would be */
void g_shape(const int *xy, int n)
{
	int i, y;

	for (y = 0; y < g_.h; y++) {
		g_.edges[2 * y] = 32767;
		g_.edges[2 * y + 1] = -32768;
	}
	for (i = 0; i < n; i++)
		walk(xy[2 * i], xy[2 * i + 1], xy[(2 * i + 2) % (2 * n)], xy[(2 * i + 3) % (2 * n)], side);
	for (y = 0; y < g_.h; y++)
		if (g_.edges[2 * y] <= g_.edges[2 * y + 1])
			g_span(g_.edges[2 * y], g_.edges[2 * y + 1], y);
}

void g_triangle(int x1, int y1, int x2, int y2, int x3, int y3)
{
	int xy[6];

	xy[0] = x1; xy[1] = y1; xy[2] = x2; xy[3] = y2; xy[4] = x3; xy[5] = y3;
	g_shape(xy, 3);
}

/* shear: how much further right the top is than the middle */
void g_ellipse2(int cx, int cy, int a, int b, int shear, int filled)
{
	long long aa, bb, in;
	int x, next, dy, s, up;

	a = abs(a);
	b = abs(b);
	aa = (2 * a + 1) * (long long)(2 * a + 1);
	bb = (2 * b + 1) * (long long)(2 * b + 1);
	x = a;
	for (dy = 0; dy <= b; dy++, x = next) {
		/* How far the next row goes */
		in = aa * bb - 4 * (long long)(dy + 1) * (dy + 1) * aa;
		for (next = x; next > 0 && 4 * (long long)next * next * bb > in; next--);
		if (dy == b)
			next = -1;
		for (up = 1; up >= (dy ? -1 : 1); up -= 2) {
			s = b ? up * (shear * dy / b) : 0;
			if (filled || next < 0)
				g_span(cx + s - x, cx + s + x, cy - up * dy);
			else {
				int from = next + 1 > x ? x : next + 1;

				if (from == 0)
					g_span(cx + s - x, cx + s + x, cy - up * dy);
				else {
					g_span(cx + s - x, cx + s - from, cy - up * dy);
					g_span(cx + s + from, cx + s + x, cy - up * dy);
				}
			}
		}
	}
}

void g_ellipse(int x, int y, int a, int b, int filled)
{
	g_ellipse2(x, y, a, b, 0, filled);
}

void g_circle(int x, int y, int r) { g_ellipse2(x, y, r, r, 0, 0); }
void g_disc(int x, int y, int r) { g_ellipse2(x, y, r, r, 0, 1); }

static long root(long long n)
{
	long r = 0, bit;

	for (bit = 1L << 28; bit; bit >>= 1)
		if ((long long)(r + bit) * (r + bit) <= n)
			r += bit;
	return r;
}

/* Part of a circle around x,y: from s to e, as seen from there, against the clock. e
 * only says where, not how far */
void g_arc(int cx, int cy, int sx, int sy, int ex, int ey, int what)
{
	long r = root((long long)sx * sx + (long long)sy * sy), l = root((long long)ex * ex + (long long)ey * ey);
	long long in = (2 * r + 1) * (long long)(2 * r + 1), under = (2 * r - 1) * (long long)(2 * r - 1), d, turn;
	int x, y, from, ok;

	sy = -sy;			/* up is up in here */
	ey = -ey;
	if (l) {
		ex = (long long)ex * r / l;
		ey = (long long)ey * r / l;
	}
	turn = (long long)sx * ey - (long long)sy * ex;
	ok = turn > 0 || (turn == 0 && (long long)sx * ex + (long long)sy * ey < 0);
	for (y = -r; y <= r; y++) {
		if (cy - y < g_.y1 || cy - y > g_.y2)
			continue;
		for (from = 0, x = -r; x <= r + 1; x++) {
			int inside = 0;

			d = 4 * ((long long)x * x + (long long)y * y);
			if (x <= r && d <= in && !(what == G_ARC && r && d < under)) {
				long long a = (long long)sx * y - (long long)sy * x, b = (long long)x * ey - (long long)y * ex;

				if (what == G_SEGMENT)
					inside = (long long)(ex - sx) * (y - sy) - (long long)(ey - sy) * (x - sx) <= 0;
				else
					inside = ok ? a >= 0 && b >= 0 : a >= 0 || b >= 0;
			}
			if (inside)
				from++;
			else if (from) {
				g_span(cx + x - from, cx + x - 1, cy - y);
				from = 0;
			}
		}
	}
}

/* Fill what has this colour, or (until) all but this colour */
void g_flood(int x, int y, int c, int until)
{
	short *seed = g_.edges;
	int n = 1, l, r, dy, on, i;

#define OPEN(x, y) ((pixel(x, y) == c) != until)
	if (x < g_.x1 || x > g_.x2 || y < g_.y1 || y > g_.y2)
		return;
	/* It has to be done where it has been */
	if ((g_.colour == c) != until || g_.action != G_SET || !OPEN(x, y))
		return;
	seed[0] = x;
	seed[1] = y;
	while (n) {
		n--;
		x = seed[2 * n];
		y = seed[2 * n + 1];
		if (!OPEN(x, y))
			continue;
		for (l = x; l > g_.x1 && OPEN(l - 1, y); l--);
		for (r = x; r < g_.x2 && OPEN(r + 1, y); r++);
		g_span(l, r, y);
		for (dy = -1; dy <= 1; dy += 2) {
			if (y + dy < g_.y1 || y + dy > g_.y2)
				continue;
			for (on = 0, i = l; i <= r; i++) {
				if (!OPEN(i, y + dy))
					on = 0;
				else if (!on) {
					on = 1;
					if (n < FILL_ROOM) {
						seed[2 * n] = i;
						seed[2 * n + 1] = y + dy;
						n++;
					}
				}
			}
		}
	}
#undef OPEN
}

void g_fill(int x, int y)
{
	int c = g_point(x, y);

	if (c >= 0)
		g_flood(x, y, c, 0);
}

/* A letter: a byte for each row, the left one is the highest bit. back: the colour
 * around it, or -1 */
void g_letter(int x, int y, const unsigned char *rows, int w, int h, int back)
{
	int i, j, bits, n;

	for (j = 0; j < h; j++, y++) {
		bits = rows[j];
		for (i = 0; i < w; i += n) {
			/* Pieces of the same colour */
			for (n = 1; i + n < w && !(((bits << n) ^ bits) & 0x80); n++);
			if (bits & 0x80)
				g_span(x + i, x + i + n - 1, y);
			else if (back >= 0)
				span(x + i, x + i + n - 1, y, back, G_SET);
			bits <<= n;
		}
	}
}

void g_text(int x, int y, const char *s)
{
	for (; *s; s++, x += 8)
		if ((unsigned char)*s >= 32 && (unsigned char)*s < 128)
			g_letter(x, y, font8[*s - 32], 8, 8, -1);
}

/* Also if the two are over each other */
void g_copy(int x, int y, int w, int h, int tx, int ty)
{
	int i, j, c, back = ty > y || (ty == y && tx > x);

	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			int m = back ? w - 1 - i : i, n = back ? h - 1 - j : j;

			c = g_point(x + m, y + n);
			if (c >= 0)
				span(tx + m, tx + m, ty + n, c, G_SET);
		}
}

int g_note(int channel, int loud, int pitch, int length)
{
	struct sound s;

	s.what = SOUND_NOTE;
	s.a[0] = channel;
	s.a[1] = -loud;
	s.a[2] = pitch;
	s.a[3] = length;
	s.a[4] = 0;
	return ioctl(1, PICOIOC_SOUND, &s) == -1 ? -1 : 0;
}

void g_quiet(void)
{
	struct sound s;

	s.what = SOUND_OFF;
	ioctl(1, PICOIOC_SOUND, &s);
}
