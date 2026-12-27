/* Runs Applications/graph/graph.c on the PC, against slow and simple ways to draw the
 * same, and against a pretend display that only gets what has changed. See run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/ioctl.h>
static int fake_ioctl(int fd, unsigned long req, void *p);
static int fake_open(const char *n, int f);
static int fake_close(int fd);
#include <fcntl.h>
#include <unistd.h>
#define ioctl fake_ioctl
#define open fake_open
#define close fake_close
#include "../../../../../Applications/graph/graph.c"
#undef ioctl
#undef open
#undef close

static unsigned char lcd[320][320], ref[320][320];
static int hidden, text = 1, fails, refuse, ssh, screen, opened, black;
static int fake_open(const char *n, int f) { if (refuse) return -1; opened++; return n[8] == '1' ? 11 : 12; }
static int fake_close(int fd) { opened--; return 0; }

static int fake_ioctl(int fd, unsigned long req, void *data)
{
	struct lcd_picture *p = data;
	int x, y, was = text | black;

	if (refuse) { errno = ENOTTY; return -1; }
	if (ssh && fd == 1) { errno = ENOTTY; return -1; }
	if (ssh ? fd != screen : fd != 1) return 1;
	if (!p) { text = 1; return 0; }
	if (p->x + p->w > 320 || p->y + p->h > 320 || p->bits != 4) { printf("FAIL bad call\n"); exit(1); }
	if (text)
		memset(lcd, 0, sizeof lcd);
	text = 0;
	if (hidden)
		return 1;
	black = 0;
	for (y = 0; y < p->h; y++)
		for (x = p->rows[2 * y]; x < p->rows[2 * y + 1] && x < p->w; x++)
			lcd[p->y + y][p->x + x] = p->pixels[y * p->stride + x / 2] >> (x & 1 ? 0 : 4) & 15;
	return was ? 2 : 0;
}

static void chk(const char *what, int ok)
{
	if (!ok && fails++ < 20)
		printf("FAIL %s\n", what);
}

static int W, H, X1, Y1, X2, Y2, C, A;
static void dot1(int x, int y)
{
	if (x < X1 || x > X2 || y < Y1 || y > Y2) return;
	unsigned char *p = &ref[y][x];
	*p = (A == G_OR ? *p | C : A == G_AND ? *p & C : A == G_XOR ? *p ^ C : A == G_INVERT ? ~*p : C) & 15;
}
static int same(void)
{
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (g_point(x, y) != ref[y][x]) return 0;
	return 1;
}
static int shown(void)
{
	int x, y, w = W << g_.wide, l = (320 - w) / 2, t = (320 - H) / 2;
	for (y = 0; y < 320; y++) for (x = 0; x < 320; x++) {
		int in = x >= l && x < l + w && y >= t && y < t + H;
		if (lcd[y][x] != (in ? ref[y - t][(x - l) >> g_.wide] : 0)) return 0;
	}
	return 1;
}
static void flood1(int x, int y, int c, int until)
{
	static int st[320 * 320 * 5][2]; int n = 0;
	if (x < X1 || x > X2 || y < Y1 || y > Y2 || A != G_SET || (C == c) != until) return;
	for (st[n][0] = x, st[n++][1] = y; n;) {
		n--; x = st[n][0]; y = st[n][1];
		if (x < X1 || x > X2 || y < Y1 || y > Y2 || (ref[y][x] == c) == until) continue;
		ref[y][x] = C;
		for (int d = 0; d < 4; d++) { st[n][0] = x + (d == 0) - (d == 1); st[n++][1] = y + (d == 2) - (d == 3); }
	}
}
/* Each point just once, whatever the lines do */
static unsigned char mark[960][960];
static void m(int x, int y) { if (x > -320 && x < 640 && y > -320 && y < 640) mark[y + 320][x + 320] = 1; }
static void marks(void) { for (int y = 0; y < 960; y++) for (int x = 0; x < 960; x++) if (mark[y][x]) dot1(x - 320, y - 320); memset(mark, 0, sizeof mark); }
static int R(int n) { return rand() % n; }
static int P(void) { return R(8) ? R(330) - 5 : R(1200) - 440; }

int main(void)
{
	int round, i, x, y;

	refuse = 1; chk("not on this screen", g_open(320, 320) == -1 && g_show() == -1); refuse = 0;
	chk("too big", g_open(321, 1) == -1 && g_open(1, 0) == -1 && g_open2(161, 9, 1) == -1);
	for (round = 0; round < 60; round++) {
		int wide = round % 3 == 2;
		if (!g_.pixels) { ssh = R(2); screen = 11 + R(2); }
		W = round % 2 ? 1 + R(320 >> wide) : 320 >> wide; H = round % 2 ? 1 + R(320) : 320;
		chk("open", g_open2(W, H, wide) == 0);
		memset(ref, 0, sizeof ref);
		X1 = Y1 = 0; X2 = W - 1; Y2 = H - 1; C = 15; A = 0;
		for (i = 0; i < 400; i++) {
			int a = P(), b = P(), c = P(), d = P(), what = R(12);
			if (!R(3)) g_colour(C = R(16));
			if (!R(5)) g_action(A = R(3) ? 0 : R(5));
			if (!R(20)) { int q = R(4); X1 = q ? 0 : R(W); Y1 = q ? 0 : R(H); X2 = q ? W - 1 : R(W); Y2 = q ? H - 1 : R(H); g_window(X1, Y1, X2, Y2); }
			switch (what) {
			case 0: g_plot(a, b); dot1(a, b); break;
			case 1: {	/* a line: never more than half a point from the true one */
				int skip = R(4), dots = R(2), dx = abs(c - a), dy = abs(d - b), n = dx > dy ? dx : dy, k;
				g_lines(a, b, c, d, skip, dots);
				for (k = 0; k <= n; k++) {
					if ((dots && k & 1) || (skip & 1 && !k) || (skip & 2 && k == n)) continue;
					double px = n ? a + (double)(c - a) * k / n : a, py = n ? b + (double)(d - b) * k / n : b;
					int fx = -1, x0 = px < 0 ? px - 1 : px, y0 = py < 0 ? py - 1 : py, best = 0, u, v;
					/* halves can go either way */
					for (v = y0 - 1; v <= y0 + 2 && !best; v++) for (u = x0 - 1; u <= x0 + 2 && !best; u++)
						if (u - px <= .5001 && px - u <= .5001 && v - py <= .5001 && py - v <= .5001) {
							unsigned char was;
							if (u < X1 || u > X2 || v < Y1 || v > Y2) { fx = 0; continue; }
							was = ref[v][u]; dot1(u, v);
							if (g_point(u, v) == ref[v][u]) best = 1; else ref[v][u] = was;
						}
					if (!best && fx) chk("a line where it should be", 0);
				}
				break; }
			case 2: { int w = R(200) - 5, h = R(200) - 5; g_fillbox(a, b, w, h); for (y = 0; y < h; y++) for (x = 0; x < w; x++) dot1(a + x, b + y); break; }
			case 3: { int w = R(60), h = R(60); g_box(a, b, w, h); for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (!x || !y || x == w - 1 || y == h - 1) dot1(a + x, b + y); break; }
			case 4: { int r = R(100); g_disc(a, b, r); for (y = -r; y <= r; y++) for (x = -r; x <= r; x++) if (4 * (x * x + y * y) <= (2 * r + 1) * (2 * r + 1)) dot1(a + x, b + y); break; }
			case 5: { long p = R(90), q = R(90), pp = (2 * p + 1) * (2 * p + 1), qq = (2 * q + 1) * (2 * q + 1);	/* its edge: all points with one outside beside them */
#define IN(x, y) (labs(x) <= p && labs(y) <= q && 4 * (long long)(x) * (x) * qq + 4 * (long long)(y) * (y) * pp <= (long long)pp * qq)
				int full = R(2); g_ellipse(a, b, p, q, full);
				for (y = -q; y <= q; y++) for (x = -p; x <= p; x++) if (IN(x, y) && (full || !IN(x + 1, y) || !IN(x - 1, y) || !IN(x, y + 1) || !IN(x, y - 1))) dot1(a + x, b + y);
				break; }
			case 6: { x = R(W); y = R(H); int c0 = ref[y][x]; g_fill(x, y); flood1(x, y, c0, 0); break; }
			case 7: { x = R(W); y = R(H); int c0 = R(16); g_flood(x, y, c0, 1); flood1(x, y, c0, 1); break; }
			case 8: { static unsigned char old[320][320]; int w = R(90), h = R(90), tx = P(), ty = P(); memcpy(old, ref, sizeof old); g_copy(a, b, w, h, tx, ty);
				for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (a + x >= 0 && a + x < W && b + y >= 0 && b + y < H && tx + x >= X1 && tx + x <= X2 && ty + y >= Y1 && ty + y <= Y2) ref[ty + y][tx + x] = old[b + y][a + x];
				break; }
			case 9: { int ch = 32 + R(95), back = R(17) - 1, a0 = A, c0 = C; g_letter(a, b, g_font8 + 8 * (ch - 32), 8, 8, back);
				for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) if (g_font8[8 * (ch - 32) + y] << x & 128) dot1(a + x, b + y); else if (back >= 0) { A = 0; C = back; dot1(a + x, b + y); A = a0; C = c0; }
				break; }
			case 10: g_clear(C); { int a0 = A; A = 0; for (y = 0; y < H; y++) for (x = 0; x < W; x++) dot1(x, y); A = a0; } break;
			case 11: {	/* a triangle: all inside, and nothing more than a point outside */
				int ax = 0, bx = 0; if (A) break;
				static unsigned char old[320][320]; memcpy(old, ref, sizeof old);
				g_triangle(a, b, c, d, ax = P(), bx = P());
				for (y = Y1; y <= Y2; y++) for (x = X1; x <= X2; x++) {
					long e1 = (long)(c - a) * (y - b) - (long)(d - b) * (x - a), e2 = (long)(ax - c) * (y - d) - (long)(bx - d) * (x - c), e3 = (long)(a - ax) * (y - bx) - (long)(b - bx) * (x - ax);
					int in = (e1 >= 0 && e2 >= 0 && e3 >= 0) || (e1 <= 0 && e2 <= 0 && e3 <= 0);
					long area = labs((long)(c - a) * (bx - b) - (long)(d - b) * (ax - a));
					if (in && area && g_point(x, y) != C) chk("inside a triangle", 0);
					ref[y][x] = g_point(x, y); if (ref[y][x] != C && ref[y][x] != old[y][x]) chk("triangle colour", 0);
				}
				break; }
			}
			if (!same()) { char t[60]; sprintf(t, "same picture, kind %d round %d", what, round); chk(t, 0); for (y = 0; y < H; y++) for (x = 0; x < W; x++) ref[y][x] = g_point(x, y); }
			if (!R(4)) { chk("show", g_show() == 0); chk("only what changed is enough", shown()); }
			if (Y1 <= Y2 && X1 <= X2 && !R(60)) { text = 1; memset(lcd, 7, sizeof lcd); g_plot(X1, Y1); { dot1(X1, Y1); g_show(); chk("after text", shown()); } }
			if (!R(60)) { hidden = 1; g_plot(0, 0); if (X1 <= X2) dot1(0, 0); g_show(); hidden = 0; memset(lcd, 0, sizeof lcd); black = 1; if (!ssh) winch(0); g_show(); chk("after the other screen", shown()); }
		}
		/* arcs: with all of the parts together it is the whole circle */
		g_window(0, 0, W - 1, H - 1); X1 = Y1 = 0; X2 = W - 1; Y2 = H - 1; A = 0;
		for (i = 0; i < 20; i++) {
			int cx = R(W), cy = R(H), sx = R(80) - 40, sy = R(80) - 40, q = R(8), k; long r;
			/* the same size, or the two are not of one circle */
			int ex = (q & 1 ? sx : sy) * (q & 2 ? 1 : -1), ey = (q & 1 ? sy : sx) * (q & 4 ? 1 : -1);
			if ((!sx && !sy) || (!ex && !ey)) continue;
			r = root((long long)sx * sx + sy * sy);
			for (k = 1; k < 3; k++) {
				g_action(A = 0); g_clear(0); g_colour(1); g_arc(cx, cy, sx, sy, ex, ey, k);
				g_action(G_OR); g_colour(2);
				g_arc(cx, cy, ex, ey, sx, sy, k);
				int both = 0, none = 0;
				for (y = 0; y < H; y++) for (x = 0; x < W; x++) { long q = 4L * (x - cx) * (x - cx) + 4L * (y - cy) * (y - cy); int c = g_point(x, y);
					if (q <= (2 * r - 3) * (2 * r - 3) && r > 2 && !c) none++;
					if (c && q > (2 * r + 3) * (2 * r + 3) && c != 2) both++; }
				if (none > 2 * r || both) chk("parts of a circle", 0);
			}
		}
		if (R(2)) { g_close(); chk("closed", text && !opened); }
	}
	printf("%d failures\n", fails);
	return fails != 0;
}
