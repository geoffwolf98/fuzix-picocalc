/*
 * draw(), on the screen of the PicoCalc: functions, curves (f(t),g(t)) and surfaces.
 *
 * What has to be drawn is first worked out with letters, and then made into a list of
 * steps in numbers. Only what has no such steps is given to Eigenmath for each point,
 * which is many times slower.
 */
#include "../../graph/graph.h"
#include "../../graph/graph_in.h"

#define CURVES 6
#define STEPS 400
#define DEEP 24
#define PW 320			/* of the picture. Below it is a line of text */
#define PH 308
#define SIDE 28			/* fields of a surface, on each side */
#define NONE (0.0 / zero_d)
static volatile double zero_d;

enum { NUM, VAR, PLUS, TIMES, POWER_N, POWER_F, F_SQRT, F_EXP, F_LOG, F_SIN, F_COS, F_TAN,
	F_ASIN, F_ACOS, F_ATAN2, F_SINH, F_COSH, F_TANH, F_ASINH, F_ACOSH, F_ATANH, F_ABS,
	F_ERF, F_ERFC, F_FLOOR, F_CEIL };

static const struct { short sym; char op; } functions[] = {
	{ LOG, F_LOG }, { SIN, F_SIN }, { COS, F_COS }, { TAN, F_TAN }, { ARCSIN, F_ASIN },
	{ ARCCOS, F_ACOS }, { SINH, F_SINH }, { COSH, F_COSH }, { TANH, F_TANH },
	{ ARCSINH, F_ASINH }, { ARCCOSH, F_ACOSH }, { ARCTANH, F_ATANH }, { ABS, F_ABS },
	{ ERF, F_ERF }, { ERFC, F_ERFC }, { FLOOR, F_FLOOR }, { CEILING, F_CEIL },
};

static struct step {
	unsigned char op;
	signed char n;
	double v;
} steps[STEPS];
static int nsteps;

static struct formula {
	short at;		/* in stack[] */
	short from, to;		/* its steps. to is 0: there are none */
} form[CURVES][2];
static char names[CURVES][40], pair[CURVES];
static struct atom *vars[2];
static double x0, x1, y01, y02, t0, t1;	/* the ranges */
static int may_gc;

static int add_step(int op, int n, double v)
{
	if (nsteps == STEPS)
		return 0;
	steps[nsteps].op = op;
	steps[nsteps].n = n;
	steps[nsteps++].v = v;
	return 1;
}

static double number(struct atom *p)
{
	push(p);
	return pop_double();
}

/* depth: how many numbers wait on the stack of value(). 0: it can not be done */
static int translate(struct atom *p, int depth)
{
	struct atom *q, *e;
	unsigned i;
	int op;

	check_stack();
	if (depth >= DEEP)
		return 0;
	if (isnum(p))
		return add_step(NUM, 0, number(p));
	if (p == symbol(PI))
		return add_step(NUM, 0, M_PI);
	if (p == symbol(EXP1))
		return add_step(NUM, 0, M_E);
	if (p == vars[0] || p == vars[1])
		return add_step(VAR, p != vars[0], 0);
	if (!iscons(p))
		return 0;
	if (car(p) == symbol(ADD) || car(p) == symbol(MULTIPLY)) {
		op = car(p) == symbol(ADD) ? PLUS : TIMES;
		if (!iscons(cdr(p)) || !translate(cadr(p), depth))
			return 0;
		for (q = cddr(p); iscons(q); q = cdr(q))
			if (!translate(car(q), depth + 1) || !add_step(op, 0, 0))
				return 0;
		return 1;
	}
	if (car(p) == symbol(POWER)) {
		q = cadr(p);
		e = caddr(p);
		if (q == symbol(EXP1))
			return translate(e, depth) && add_step(F_EXP, 0, 0);
		if (isrational(e) && number(e) == (int)number(e) && fabs(number(e)) <= 16)
			return translate(q, depth) && add_step(POWER_N, number(e), 0);
		if (isnum(q) && number(q) < 0)
			return 0;	/* complex */
		if (isnum(e) && number(e) == 0.5)
			return translate(q, depth) && add_step(F_SQRT, 0, 0);
		return translate(q, depth) && translate(e, depth + 1) && add_step(POWER_F, 0, 0);
	}
	if (car(p) == symbol(ARCTAN)) {
		e = iscons(cddr(p)) ? caddr(p) : one;
		return translate(cadr(p), depth) && translate(e, depth + 1) && add_step(F_ATAN2, 0, 0);
	}
	for (i = 0; i < sizeof(functions) / sizeof(*functions); i++)
		if (car(p) == symbol(functions[i].sym))
			return translate(cadr(p), depth) && add_step(functions[i].op, 0, 0);
	return 0;
}

static double value(const struct formula *f, double a, double b)
{
	double s[DEEP + 2], x, r;
	int n = 0, i, k;

	for (i = f->from; i < f->to; i++) {
		x = n ? s[n - 1] : 0;
		switch (steps[i].op) {
		case NUM: s[n++] = steps[i].v; continue;
		case VAR: s[n++] = steps[i].n ? b : a; continue;
		case PLUS: n--; s[n - 1] += x; continue;
		case TIMES: n--; s[n - 1] *= x; continue;
		case POWER_F: n--; s[n - 1] = pow(s[n - 1], x); continue;
		case F_ATAN2: n--; s[n - 1] = atan2(s[n - 1], x); continue;
		case POWER_N:
			for (r = 1, k = abs(steps[i].n); k; k >>= 1, x *= x)
				if (k & 1)
					r *= x;
			x = steps[i].n < 0 ? 1 / r : r;
			break;
		case F_SQRT: x = sqrt(x); break;
		case F_EXP: x = exp(x); break;
		case F_LOG: x = log(x); break;
		case F_SIN: x = sin(x); break;
		case F_COS: x = cos(x); break;
		case F_TAN: x = tan(x); break;
		case F_ASIN: x = asin(x); break;
		case F_ACOS: x = acos(x); break;
		case F_SINH: x = sinh(x); break;
		case F_COSH: x = cosh(x); break;
		case F_TANH: x = tanh(x); break;
		case F_ASINH: x = asinh(x); break;
		case F_ACOSH: x = acosh(x); break;
		case F_ATANH: x = atanh(x); break;
		case F_ABS: x = fabs(x); break;
		case F_ERF: x = erf(x); break;
		case F_ERFC: x = erfc(x); break;
		case F_FLOOR: x = floor(x); break;
		case F_CEIL: x = ceil(x); break;
		}
		s[n - 1] = x;
	}
	return s[0];
}

/* Evaluates what is on the stack. 0: it was stopped, and the stack is as before without it */
static int attempt(int numbers)
{
	jmp_buf outer;
	int s_tos, s_level, s_fcount, s_expanding, s_keep, s_quiet;
	int ok = 1;

	memcpy(&outer, &jmpbuf, sizeof(outer));
	s_tos = tos - 1;
	s_level = eval_level;
	s_fcount = fcount;
	s_expanding = expanding;
	s_keep = keep;
	s_quiet = quiet;
	keep = notes;
	quiet = 1;
	if (setjmp(jmpbuf)) {
		tos = s_tos;
		eval_level = s_level;
		fcount = s_fcount;
		expanding = s_expanding;
		ok = 0;
	} else {
		evalf();
		if (numbers)
			floatfunc();
	}
	keep = s_keep;
	quiet = s_quiet;
	memcpy(&jmpbuf, &outer, sizeof(outer));
	return ok;
}

static void set_var(int i, double v)
{
	if (!vars[i])
		return;
	push_double(v);
	set_symbol(vars[i], pop(), get_usrfunc(vars[i]));
}

static int over(void)		/* stopped, or no memory */
{
	return interrupt || drawing != 1;
}

/* The value of a formula, or not a number */
static double calculate(int c, int part, double a, double b)
{
	struct formula *f = &form[c][part];
	struct atom *p;

	if (f->to)
		return value(f, a, b);
	if (may_gc && alloc_count > 1500)
		gc();
	set_var(0, a);
	set_var(1, b);
	push(stack[f->at]);
	if (!attempt(1))
		return NONE;
	p = pop();
	return isnum(p) ? number(p) : NONE;
}

static int contains(struct atom *p, struct atom *s)
{
	int i;

	check_stack();
	if (p == s)
		return 1;
	if (istensor(p))
		for (i = 0; i < p->u.tensor->nelem; i++)
			if (contains(p->u.tensor->elem[i], s))
				return 1;
	for (; iscons(p); p = cdr(p))
		if (contains(car(p), s))
			return 1;
	return 0;
}

static void range(char *name, double *from, double *to)
{
	struct atom *p;
	double a, b;

	push(lookup(name));
	if (!attempt(1))
		return;
	p = pop();
	if (!istensor(p) || p->u.tensor->nelem != 2 || !isnum(p->u.tensor->elem[0]) || !isnum(p->u.tensor->elem[1]))
		return;
	a = number(p->u.tensor->elem[0]);
	b = number(p->u.tensor->elem[1]);
	if (a < b) {
		*from = a;
		*to = b;
	}
}

/*** The keys ***/

static struct termios was;
static int have_keys, is_open;
enum { UP = 256, DOWN, RIGHT, LEFT };

static int get(int tenths)
{
	struct termios t = was;
	unsigned char c;

	t.c_lflag &= ~(ICANON | ECHO);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = tenths;
	tcsetattr(0, TCSANOW, &t);
	return read(0, &c, 1) == 1 ? c : 0;
}

static int key(int tenths)
{
	int c;

	if (!have_keys)
		return 0;
	c = get(tenths);
	if (c != 27)
		return c == '\n' || c == '\r' || c == 4 ? 'q' : c;
	c = get(2);
	if (!c)
		return 'q';
	if (c == '[' || c == 'O')
		c = get(2);
	return c >= 'A' && c <= 'D' ? UP + c - 'A' : ' ';
}

/*** The picture ***/

static int grey = 7;		/* for text. A surface needs 1 to 7 itself */

static void line_below(const char *s)
{
	g_colour(0);
	g_fillbox(0, PH, 320, 320 - PH);
	g_colour(grey);
	g_text(0, PH + 3, s);
}

static void put32(unsigned char *p, unsigned long v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

static void save(void)
{
	static const char file[] = "draw.bmp";
	unsigned char h[118];
	int fd, i, bad = 0;

	memset(h, 0, sizeof(h));
	h[0] = 'B';
	h[1] = 'M';
	put32(h + 2, sizeof(h) + 320L * 160);
	put32(h + 10, sizeof(h));
	put32(h + 14, 40);
	put32(h + 18, 320);
	put32(h + 22, 320);
	h[26] = 1;
	h[28] = 4;
	for (i = 0; i < 16; i++) {
		h[54 + 4 * i] = g_.palette[3 * i + 2];
		h[55 + 4 * i] = g_.palette[3 * i + 1];
		h[56 + 4 * i] = g_.palette[3 * i];
	}
	fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd == -1)
		bad = 1;
	else {
		bad = write(fd, h, sizeof(h)) != sizeof(h);
		for (i = 319; i >= 0 && !bad; i--)
			bad = write(fd, g_.pixels + i * 160, 160) != 160;
		close(fd);
	}
	line_below(bad ? "draw.bmp could not be saved" : "saved as draw.bmp");
}

static double step_of(double span)	/* the way from one line to the next */
{
	double p = pow(10, floor(log10(span / 5))), m = span / 5 / p;

	return p * (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10);
}

static int px(double x)
{
	x = (x - x0) / (x1 - x0) * (PW - 1);
	return x < -9999 ? -9999 : x > 9999 ? 9999 : (int)floor(x + 0.5);
}

static int py(double y)
{
	y = (y02 - y) / (y02 - y01) * (PH - 1);
	return y < -9999 ? -9999 : y > 9999 ? 9999 : (int)floor(y + 0.5);
}

static void axes(void)
{
	double s, v, n;
	char text[24];
	int at, pass, ox = px(0), oy = py(0), w;

	g_clear(0);
	g_window(0, 0, PW - 1, PH - 1);
	for (pass = 0; pass < 2; pass++) {
		s = step_of(x1 - x0);
		for (n = ceil(x0 / s); (v = n * s) <= x1; n++) {
			at = px(v);
			g_colour(pass ? 7 : 8);
			if (!pass)
				g_line(at, 0, at, PH - 1);
			else if (n != 0) {
				w = 8 * sprintf(text, "%.6g", v);
				/* All of the number has to fit */
				if (at - w / 2 >= 0 && at + w / 2 <= PW)
					g_text(at - w / 2, oy < 0 ? 2 : oy > PH - 12 ? PH - 10 : oy + 3, text);
			}
		}
		s = step_of(y02 - y01);
		for (n = ceil(y01 / s); (v = n * s) <= y02; n++) {
			at = py(v);
			if (!pass)
				g_line(0, at, PW - 1, at);
			else if (n != 0) {
				w = 8 * sprintf(text, "%.6g", v);
				if (at >= 4 && at <= PH - 5)
					g_text(ox < 0 ? 2 : ox > PW - w - 4 ? PW - w - 2 : ox + 4, at - 4, text);
			}
		}
		g_colour(15);
		g_line(ox, 0, ox, PH - 1);
		g_line(0, oy, PW - 1, oy);
	}
}

/* Returns a key if one was pressed before it was done, or 'q' if it has to stop */
static int curves(int count)
{
	int c, i, n, k, x, y, lx = 0, ly = 0, had;
	double a, vx, vy;

	axes();
	for (c = 0; c < count; c++) {
		g_colour(c + 9);
		g_text(2, 2 + 10 * c, names[c]);
	}
	g_show();
	for (c = 0; c < count; c++) {
		had = 0;
		n = pair[c] ? 500 : PW;
		for (i = 0; i <= n; i++) {
			if (pair[c]) {
				a = t0 + (t1 - t0) * i / n;
				vx = calculate(c, 0, a, 0);
				vy = calculate(c, 1, a, 0);
			} else {
				vx = a = x0 + (x1 - x0) * i / (PW - 1);
				vy = calculate(c, 1, a, 0);
			}
			if (over())
				return 'q';
			if (i % 16 == 0) {
				g_show();
				k = key(0);
				if (k)
					return k;
			}
			if (!isfinite(vx) || !isfinite(vy)) {
				had = 0;
				continue;
			}
			x = px(vx);
			y = py(vy);
			g_colour(c + 9);
			/* From below to above at once is no line: 1/x, tan(x) */
			if (had && !((y < 0 && ly >= PH) || (y >= PH && ly < 0)))
				g_line(lx, ly, x, y);
			else
				g_plot(x, y);
			had = 1;
			lx = x;
			ly = y;
		}
	}
	return 0;
}

static int by_size(const void *a, const void *b)
{
	double d = *(const double *)a - *(const double *)b;

	return d < 0 ? -1 : d > 0;
}

/* The height for what is there. Not for the few highest: tan(x) */
static void fit(int count)
{
	double v[CURVES * 40], y;
	int c, i, n = 0;

	for (c = 0; c < count; c++)
		for (i = 0; i < 40 && !over(); i++) {
			y = calculate(c, 1, pair[c] ? t0 + (t1 - t0) * i / 39 : x0 + (x1 - x0) * i / 39, 0);
			if (isfinite(y))
				v[n++] = y;
		}
	if (!n)
		return;
	qsort(v, n, sizeof(*v), by_size);
	i = n / 20;
	y = v[n - 1 - i] - v[i];
	if (y <= 0)
		y = fabs(v[i]) > 0 ? fabs(v[i]) : 1;
	y01 = v[i] - y / 8;
	y02 = v[n - 1 - i] + y / 8;
}

static void zoom(double *a, double *b, double by)
{
	double m = (*a + *b) / 2, h = (*b - *a) / 2 * by;

	if (h > 1e-9 * (1 + fabs(m)) && h < 1e12) {
		*a = m - h;
		*b = m + h;
	}
}

static void move(double *a, double *b, double by)
{
	double d = (*b - *a) * by;

	*a += d;
	*b += d;
}

static float *height;		/* of the corners of the fields */
static double lowest, highest;

static int measure(void)
{
	int i, k;
	double v;

	lowest = 1e300;
	highest = -1e300;
	for (i = 0; i <= SIDE; i++) {
		for (k = 0; k <= SIDE; k++) {
			v = calculate(0, 1, x0 + (x1 - x0) * i / SIDE, y01 + (y02 - y01) * k / SIDE);
			if (over())
				return 'q';
			if (!(fabs(v) < 1e30))
				v = NONE;
			height[i * (SIDE + 1) + k] = v;
			if (v < lowest)
				lowest = v;
			if (v > highest)
				highest = v;
		}
		g_colour(9);
		g_fillbox(60, PH / 2, 200 * i / SIDE, 4);
		g_show();
		k = key(0);
		if (k)
			return k;
	}
	return 0;
}

static void surface(int turn, int tilt)
{
	static short sx[SIDE + 1][SIDE + 1], sy[SIDE + 1][SIDE + 1];
	double a = turn * M_PI / 180, b = tilt * M_PI / 180, x, y, z;
	double sa = sin(a), ca = cos(a), sb = sin(b), cb = cos(b), span = highest - lowest;
	int i, k, m, n, c, i1, k1;
	char text[80];
	float *h, mean;

	for (i = 0; i <= SIDE; i++)
		for (k = 0; k <= SIDE; k++) {
			x = 2.0 * i / SIDE - 1;
			y = 2.0 * k / SIDE - 1;
			z = height[i * (SIDE + 1) + k];
			z = isfinite(z) && span > 0 ? (z - lowest) / span * 1.3 - 0.65 : 0;
			sx[i][k] = PW / 2 + 108 * (x * ca - y * sa);
			sy[i][k] = PH / 2 + 8 + 108 * ((x * sa + y * ca) * sb - z * cb);
		}
	g_clear(0);
	/* What is behind comes first */
	for (m = 0; m < SIDE; m++)
		for (n = 0; n < SIDE; n++) {
			i = sa >= 0 ? m : SIDE - 1 - m;
			k = ca >= 0 ? n : SIDE - 1 - n;
			i1 = i + 1;
			k1 = k + 1;
			h = height + i * (SIDE + 1) + k;
			mean = (h[0] + h[1] + h[SIDE + 1] + h[SIDE + 2]) / 4;
			if (!isfinite(mean))
				continue;
			c = span > 0 ? (mean - lowest) / span * 7 : 3;
			g_colour(1 + (c > 6 ? 6 : c));
			g_triangle(sx[i][k], sy[i][k], sx[i1][k], sy[i1][k], sx[i1][k1], sy[i1][k1]);
			g_triangle(sx[i][k], sy[i][k], sx[i][k1], sy[i][k1], sx[i1][k1], sy[i1][k1]);
			g_colour(0);
			g_line(sx[i][k], sy[i][k], sx[i1][k], sy[i1][k]);
			g_line(sx[i][k], sy[i][k], sx[i][k1], sy[i][k1]);
			g_line(sx[i1][k1], sy[i1][k1], sx[i1][k], sy[i1][k]);
			g_line(sx[i1][k1], sy[i1][k1], sx[i][k1], sy[i][k1]);
		}
	g_colour(15);
	g_text(2, 2, names[0]);
	g_colour(grey);
	snprintf(text, sizeof(text), "%.8s %.4g to %.4g  %.8s %.4g to %.4g",
		printname(vars[0]), x0, x1, printname(vars[1]), y01, y02);
	g_text(2, 12, text);
	if (lowest <= highest)
		sprintf(text, "height %.5g to %.5g", lowest, highest);
	else
		strcpy(text, "no values here");
	g_text(2, 22, text);
}

static void colours(int solid)
{
	static const unsigned char line[][3] = { { 90, 200, 255 }, { 255, 190, 60 }, { 110, 230, 110 },
		{ 255, 110, 110 }, { 210, 140, 255 }, { 255, 255, 120 } };
	static const unsigned char field[][3] = { { 40, 60, 160 }, { 30, 110, 200 }, { 30, 160, 170 },
		{ 60, 180, 90 }, { 190, 200, 60 }, { 240, 160, 50 }, { 240, 90, 60 } };
	int i;

	for (i = 0; i < 6; i++)
		g_palette(9 + i, line[i][0], line[i][1], line[i][2]);
	g_palette(7, 180, 180, 180);
	g_palette(8, 45, 45, 55);
	grey = solid ? 8 : 7;
	if (solid)
		g_palette(8, 180, 180, 180);
	if (solid)
		for (i = 0; i < 7; i++)
			g_palette(1 + i, field[i][0], field[i][1], field[i][2]);
}

/* Until the last key */
static void look(int count, int solid)
{
	double sx0 = x0, sx1 = x1, sy0 = y01, sy1 = y02;
	int k = 0, turn = 30, tilt = 35, again = 1, shown = 0;

	have_keys = isatty(0) && tcgetattr(0, &was) == 0;
	colours(solid);
	while (k != 'q') {
		k = 0;
		if (solid && again) {
			g_clear(0);
			k = measure();
		}
		if (!k) {
			if (solid)
				surface(turn, tilt);
			else
				k = curves(count);
			g_window(0, 0, 319, 319);
		}
		again = 1;
		if (!k)
			line_below(solid ? "arrows turn  + - zoom  s save  q end" : "arrows  + - zoom  a fit  0 back  q end");
		if (!have_keys) {
			g_show();
			sleep(3);
			break;
		}
		do {
			shown = g_show();
			if (!k)
				k = key(5);
			if (k == 's') {
				save();
				k = 0;
			}
			if (interrupt || shown == -1)
				k = 'q';
		} while (!k);
		g_window(0, 0, 319, 319);
		if (solid && k >= UP) {
			again = 0;
			if (k == LEFT || k == RIGHT)
				turn = (turn + (k == LEFT ? 15 : 345)) % 360;
			else
				tilt += k == UP ? (tilt < 80 ? 10 : 0) : tilt > 10 ? -10 : 0;
			continue;
		}
		switch (k) {
		case LEFT: move(&x0, &x1, -0.25); break;
		case RIGHT: move(&x0, &x1, 0.25); break;
		case UP: move(&y01, &y02, 0.25); break;
		case DOWN: move(&y01, &y02, -0.25); break;
		case '+':
		case '=':
		case '-':
			zoom(&x0, &x1, k == '-' ? 2 : 0.5);
			zoom(&y01, &y02, k == '-' ? 2 : 0.5);
			break;
		case 'a':
			if (!solid)
				fit(count);
			break;
		case '0':
			x0 = sx0;
			x1 = sx1;
			y01 = sy0;
			y02 = sy1;
			break;
		default:
			if (solid)
				again = 0;
		}
	}
}

/* Also after an error */
static void draw_end(void)
{
	if (have_keys)
		tcsetattr(0, TCSANOW, &was);
	have_keys = 0;
	if (is_open)
		g_close();
	is_open = 0;
}

static void draw_all(struct atom *p1)
{
	struct atom *arg[CURVES + 2], *p, *q;
	int n = 0, i, k, solid = 0, chosen = 0;

	for (p = cdr(p1); iscons(p); p = cdr(p)) {
		if (n == CURVES + 2)
			stopf("draw: too many");
		arg[n++] = car(p);
	}
	vars[1] = NULL;
	vars[0] = symbol(X_LOWER);
	if (n > 2 && isusersymbol(arg[n - 1]) && isusersymbol(arg[n - 2]) && arg[n - 1] != arg[n - 2]) {
		vars[1] = arg[n - 1];
		vars[0] = arg[n - 2];
		n -= 2;
		solid = chosen = 1;
	} else if (n > 1 && isusersymbol(arg[n - 1])) {
		vars[0] = arg[--n];
		chosen = 1;
	}
	if (n < 1 || n > CURVES || (solid && n > 1))
		stopf("draw: up to 6 functions, or one with two variables");

	x0 = y01 = -10;
	x1 = y02 = 10;
	t0 = -M_PI;
	t1 = M_PI;
	range("xrange", &x0, &x1);
	range("yrange", &y01, &y02);
	range("trange", &t0, &t1);

	/* A curve (f,g) without a variable has t */
	if (!chosen)
		for (i = 0; i < n; i++)
			if (istensor(arg[i]) && contains(arg[i], symbol(T_LOWER)))
				vars[0] = symbol(T_LOWER);
	for (i = 0; i < 2 && vars[i]; i++) {
		save_symbol(vars[i]);
		set_symbol(vars[i], symbol(NIL), get_usrfunc(vars[i]));
	}
	nsteps = 0;
	for (i = 0; i < n; i++) {
		outbuf_init();
		infixform_expr(arg[i]);
		snprintf(names[i], 39, "%s", outbuf);
		push(arg[i]);
		p = attempt(0) ? pop() : arg[i];
		if (over())
			return;
		if (!chosen && n == 1 && !istensor(p) && contains(p, symbol(X_LOWER)) && contains(p, symbol(Y_LOWER))) {
			vars[1] = symbol(Y_LOWER);
			save_symbol(vars[1]);
			set_symbol(vars[1], symbol(NIL), get_usrfunc(vars[1]));
			solid = 1;
		}
		pair[i] = istensor(p);
		if (pair[i] && (p->u.tensor->nelem != 2 || solid))
			stopf("draw: a curve has two parts, (f,g)");
		push(p);	/* so that it is not collected */
		for (k = 0; k < 2; k++) {
			q = pair[i] ? p->u.tensor->elem[k] : p;
			push(q);
			form[i][k].at = tos - 1;
			form[i][k].from = nsteps;
			form[i][k].to = 0;
			if (!pair[i] && k == 0)
				continue;
			if (translate(q, 0))
				form[i][k].to = nsteps;
			else
				nsteps = form[i][k].from;
		}
	}
	if (solid && !height) {
		height = malloc((SIDE + 1) * (SIDE + 1) * sizeof(*height));
		if (!height)
			no_memory();
	}
	fflush(stdout);
	if (g_open(320, 320))
		stopf(errno == ENOMEM ? "draw: no memory for the picture" :
			"draw: no picture. It is on the PicoCalc, over ssh only for root");
	/* As wide as high for the same numbers */
	if (!solid)
		zoom(&x0, &x1, (double)PW / PH);
	is_open = 1;
	look(n, solid);
	draw_end();
}

void eval_draw(struct atom *p1)
{
	int h = tos, n = notes;

	if (drawing)
		stopf("draw in draw");
	may_gc = fcount == 0;
	drawing = 1;
	draw_all(p1);
	if (drawing & 2)
		fputs("Stop: out of memory\n", stdout);
	drawing = 0;
	interrupt = 0;
	/* The variables are as before */
	restore_all(n);
	tos = h;
	push_symbol(NIL);
}
