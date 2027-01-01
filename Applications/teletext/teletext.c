/*
 * teletext.c - reads teletext on the PicoCalc: pages in TTI files, from services on the
 * internet or from a folder. New for FUZIX.
 *
 * How a page is drawn follows the standard, ETSI EN 300 706 (level 1), checked against
 * vbit-iv by Peter Kwan. The letters are those of the SAA5050, see mkfont.py.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include "../graph/graph.h"
#include "../../Kernel/platform/platform-rpipico/pico_ioctl.h"
#include "font.h"
#include "../graph/graph_in.h"

#define CACHE "/tmp/teletext"
#define ROWS 25
#define CW 8
#define MENU_ROWS 20			/* services on one screen */
#define PER_ROW 5			/* numbers of pages in the list of p */
#define PER_PART (20 * PER_ROW)		/* and on one screen */
#define CH 12
#define OLD_PAGE (10 * 60)		/* look for a newer one after so many seconds */
#define OLD_INDEX (60 * 60)
#define MAXFILE 160000L
#define COLLECT 2000000L			/* bytes to collect at most, /tmp is for all */
#define AHEAD 3				/* pages after this one to collect. Few: the servers are those of volunteers */

/* On GitHub as owner/name or owner/name:folder, or an https: folder of a Subversion server.
 * set: the letters, as in national[], or -1 for what the page says. No name: a heading */
static const struct service { const char *name, *repo, *about; signed char set; } services[] = {
	{NULL, NULL, "English", -1},
	{"ceefax", "https://feeds.nmsni.co.uk/svn/ceefax/Worldwide/", "live news, by NMS", -1},
	{"teefax", "teletexx/service-teefax", "since 2015, every day", -1},
	{"oracle", "BrettRogersUK/oracle-teletext-recreation", "ITV and Channel 4", -1},
	{"spark", "spark-teletext/spark-teletext", "from TVARK", -1},
	{"nemetext", "JamieNemeth/nemetext", "Jamie Nemeth", -1},
	{"artfax", "teletexx/service-artfax", "pictures", -1},
	{"webfax", "Webfax-Teletext/Webfax-Teletext", "Webfax 1", -1},
	{"webfax2", "Webfax-Teletext/Webfax2-Teletext", "Webfax 2", -1},
	{NULL, NULL, "Ceefax with regional news, live", -1},
	{"london", "https://feeds.nmsni.co.uk/svn/ceefax/London/", "London", -1},
	{"south", "https://feeds.nmsni.co.uk/svn/ceefax/South/", "South", -1},
	{"southwest", "https://feeds.nmsni.co.uk/svn/ceefax/SouthWest/", "South West", -1},
	{"west", "https://feeds.nmsni.co.uk/svn/ceefax/West/", "West", -1},
	{"wales", "https://feeds.nmsni.co.uk/svn/ceefax/Wales/", "Wales", -1},
	{"scotland", "https://feeds.nmsni.co.uk/svn/ceefax/Scotland/", "Scotland", -1},
	{"ireland", "https://feeds.nmsni.co.uk/svn/ceefax/NorthernIreland/", "Northern Ireland", -1},
	{"east", "https://feeds.nmsni.co.uk/svn/ceefax/East/", "East", -1},
	{"eastmids", "https://feeds.nmsni.co.uk/svn/ceefax/EastMidlands/", "East Midlands", -1},
	{"yorks", "https://feeds.nmsni.co.uk/svn/ceefax/Yorks&Lincs/", "Yorks and Lincs", -1},
	{NULL, NULL, "Television of today", -1},
	{"nos", "https://teletekst-data.nos.nl/page/", "Dutch, live", 0},
	{"zdf", "ttxsnap/zdf", "German", -1},
	{"3sat", "ttxsnap/3sat", "German", -1},
	{"arte", "ttxsnap/arte", "German", -1},
	{"rtl", "ttxsnap/rtl", "German", -1},
	{"svt", "ttxsnap/svt", "Swedish", -1},
	{"yle", "ttxsnap/yle", "Finnish", -1},
	{"tve", "ttxsnap/tve", "Spanish", 5},
	{NULL, NULL, "Old and unusual, English", -1},
	{"bbc1980", "teletexx/service-bbc1980", "as in 1980", -1},
	{"s4c1999", "JamieNemeth/tti-teletext-restorations:S4C-1999-04-05-2221-0107-288825F6", "Wales, 5 April 1999", -1},
	{"archive", "teletexx/service-archive", "pages saved from old", -1},
	{"turner", "teletexx/service-turner", "Turner", -1},
	{"digi2k", "teletexx/service-digitiser2k", "Digitiser 2000", -1},
	{"xenofax", "teletexx/xenofax", "Xenofax", -1},
	{"wiki", "teletexx/service-wiki", "pages by all", -1},
	{"kindie", "teletexx/service-kindie", "Kindie", -1},
	{"nikkutext", "nikstohn/nikkutext", "Nikkutext", -1},
	{"telefax", "Telefaxed/telefax", "Telefax", -1},
	{"ceefax100", "GlassOnTin/ceefax-100:pages", "computers of 1980", -1},
	{"chunky", "teletext-services/teletext-services:CHUNKYTEXT", "Chunkytext", -1},
	{"text64", "teletext-services/teletext-services:TELETEXT64", "for the C64", -1},
	{NULL, NULL, "More television, saved at times", -1},
	{"ard", "teletext-services/teletext-services:ARD-TEXT", "German", -1},
	{"hr", "teletext-services/teletext-services:HR-TEXT", "German", -1},
	{"ndr", "teletext-services/teletext-services:NDR", "German", -1},
	{"wdr", "teletext-services/teletext-services:WDR-TEXT", "German", -1},
	{"swrbw", "teletext-services/teletext-services:SWR-BW", "German", -1},
	{"swrrp", "teletext-services/teletext-services:SWR-RP", "German", -1},
	{"zdfinfo", "teletext-services/teletext-services:ZDFINFO", "German", -1},
	{"zdfneo", "teletext-services/teletext-services:ZDFNEO", "German", -1},
	{"orf1", "teletext-services/teletext-services:ORF1", "Austria", -1},
	{"orf2", "teletext-services/teletext-services:ORF2", "Austria", -1},
	{"orf3", "teletext-services/teletext-services:ORF3", "Austria", -1},
	{"orfsport", "teletext-services/teletext-services:ORFSPORT", "Austria", -1},
	{"srf1", "teletext-services/teletext-services:SRF1", "Swiss, German", -1},
	{"srf2", "teletext-services/teletext-services:SRF2", "Swiss, German", -1},
	{"srfinfo", "teletext-services/teletext-services:SRFINFO", "Swiss, German", -1},
	{"rts1", "teletext-services/teletext-services:RTS1", "Swiss, French", -1},
	{"rts2", "teletext-services/teletext-services:RTS2", "Swiss, French", -1},
	{"rsi1", "teletext-services/teletext-services:RSILA1", "Swiss, Italian", -1},
	{"rsi2", "teletext-services/teletext-services:RSILA2", "Swiss, Italian", -1},
	{"dr", "teletext-services/teletext-services:DR-TEKST-TV", "Danish", -1},
	{"rtp", "teletext-services/teletext-services:RTP", "Portuguese", -1},
	{"antena3", "teletext-services/teletext-services:ANTENA3", "Spanish", -1},
	{"lasexta", "teletext-services/teletext-services:LASEXTA", "Spanish", -1},
	{"mtva", "teletext-services/teletext-services:MTVA-TXT", "Hungarian", -1},
	{"tvp1", "teletext-services/teletext-services:TLGZ-TG1", "Polish", 7},
	{"tvp2", "teletext-services/teletext-services:TLGZ-TG2", "Polish", 7},
	{"tvp3", "teletext-services/teletext-services:TLGZ-OTV", "Polish", 7},
	{"polonia", "teletext-services/teletext-services:TLGZ-SAT", "Polish", 7},
	{"tvpsport", "teletext-services/teletext-services:TLGZ-SPO", "Polish", 7},
	{"historia", "teletext-services/teletext-services:TLGZ-HIS", "Polish", 7},
	{"kultura", "teletext-services/teletext-services:TLGZ-KUL", "Polish", 7},
	{NULL, NULL, "Made by fans abroad", -1},
	{"bollen", "https://feeds.bmn-online.nl/svn/teletext/bollentekst/", "Dutch", -1},
	{"hbn1", "https://feeds.bmn-online.nl/svn/teletext/hbn1/", "Dutch", -1},
	{"bmn1", "teletext-services/teletext-services:BMN1", "Dutch", -1},
	{"nosnews", "teletext-services/teletext-services:NOSNEWS", "Dutch", -1},
	{"archief", "teletext-services/teletext-services:TELETEKSTARCHIEF", "Dutch, old pages", -1},
	{"hbn", "teletext-services/teletext-services:HBN-TEKSTI-TV", "Finnish", -1},
	{"forum64", "teletext-services/teletext-services:FORUM64", "German, C64", -1},
};
#define SERVICES ((int)(sizeof(services) / sizeof(services[0])))

/* have: 0 not here, 1 here, 2 read, -1 it cannot be had, -2 not known whether it exists.
 * parts: how many it has, 0 not counted yet */
static struct entry { unsigned short page; signed char have; unsigned char parts; char *path; } *pages;
static short *shown;			/* those that are here, for the list of p */
static int nshown;
static int npages;
static char *paths;			/* the text that pages[] leads to */
static char service[40], repo[130], folder[200];	/* one of repo and folder */

static char *text;			/* the file of this page */
static long textlen;
static int page, sub, subs;		/* on show, or 0 */
static int listing;			/* the list of services is on show */
static int numbers;			/* the numbers of all pages are on show: part 1, 2.. */
static int chosen;			/* the one with the bar, in shown[] */
static int fetching;			/* and we wait for it */
static int bg_pid, bg_at, bg_fails;	/* collects a page while another is read */
static long bg_bytes;
static time_t bg_next;
static char bg_file[80];
static int letters, forced = -1;	/* the national letters of this page */
static int nos, near[2];		/* the Dutch one: no list, a page names its neighbours */
static int quiet, quiet_error;		/* this is the copy of us that collects for it */
static int me;				/* our process: others can run at the same time */
static int helping;			/* the help is on show */
static int picked;			/* the bar on the list of services */
static int pending;			/* p or h came while this page was looked for */
static int target;			/* the page that is on its way */
static int pushed;			/* a key that ended a search, still to be done */
static int wanted;			/* a number typed while another page was coming */
static unsigned char cell[ROWS][40];
static char flashes[ROWS];
static int links[6], seconds;		/* the coloured keys. How long a part stays */
static int reveal, hold, flash_off;
static int zoom;			/* twice as high: 1 the upper half, 2 the lower one */
static char typed[4];
static char message[42];
static time_t turned;			/* when this part came */
static int back[16], nback;
static struct termios before;
static volatile char stop;

/* ---- the picture ---- */

/* ---- a terminal in place of the picture: 40 by 27, UTF-8 ---- */

struct on_terminal {
	unsigned short code;		/* Unicode, or MOSAIC and the six blocks */
	unsigned char colours, flash;
};
#define MOSAIC 0xE000
#define T_ROWS 27
static struct on_terminal *term, *was;	/* NULL: we draw a picture */
static volatile char term_all;

static void t_put(int x, int y, int code, int fg, int bg, int flash)
{
	struct on_terminal *t = term + y * 40 + x;

	if (x < 0 || x > 39)
		return;
	t->code = code;
	t->colours = fg << 4 | bg;
	t->flash = flash;
}

static void t_text(int x, int y, const char *s, int fg, int bg)
{
	for (; *s; s++)
		t_put(x++, y, *s, fg, bg, 0);
}

static void t_bar(int x, int y, int n)
{
	for (; n > 0; n--, x++)
		term[y * 40 + x].colours = 0 << 4 | 7;
}

static int t_letter(int c)
{
	static const char spots[] = "#$@[\\]^_`{|}~";
	const char *spot = strchr(spots, c);

	return c == 127 ? 0x25A0 : spot ? national_code[letters][spot - spots] : c;
}

/* part: -1, or the upper or lower half of a high one */
static int t_mosaic(int c, int part)
{
	int a = c & 3, b = c >> 2 & 3, d = (c >> 4 & 1) | (c >> 5 & 2);

	if (part == 0)
		d = b, b = a;
	else if (part == 1)
		a = b, b = d;
	return MOSAIC + (a | b << 2 | d << 4);
}

static int utf8(char *p, long c)
{
	if (c >= MOSAIC && c < MOSAIC + 64) {
		c -= MOSAIC;
		c = c == 0 ? 32 : c == 63 ? 0x2588 : c == 21 ? 0x258C : c == 42 ? 0x2590
			: 0x1FB00 + c - 1 - (c > 21) - (c > 42);
	}
	if (c < 0x80) {
		p[0] = c;
		return 1;
	}
	if (c < 0x800) {
		p[0] = 0xC0 | c >> 6;
		p[1] = 0x80 | (c & 63);
		return 2;
	}
	if (c < 0x10000L) {
		p[0] = 0xE0 | c >> 12;
		p[1] = 0x80 | (c >> 6 & 63);
		p[2] = 0x80 | (c & 63);
		return 3;
	}
	p[0] = 0xF0 | c >> 18;
	p[1] = 0x80 | (c >> 12 & 63);
	p[2] = 0x80 | (c >> 6 & 63);
	p[3] = 0x80 | (c & 63);
	return 4;
}

static void t_write(const char *b, int n)
{
	int k;

	while (n > 0) {
		k = write(1, b, n);
		if (k < 0 && errno != EINTR)
			return;
		if (k > 0) {
			b += k;
			n -= k;
		}
	}
}

/* Only what has changed goes out */
static void t_show(void)
{
	static const unsigned char colour[8] = {16, 196, 46, 226, 21, 201, 51, 231};
	char b[600];
	int i, n = 0, at = -1, look = -1, now, all = term_all;

	if (all) {
		term_all = 0;
		n = sprintf(b, "\033[0m\033[2J");
	}
	for (i = 0; i < T_ROWS * 40; i++) {
		if (!all && !memcmp(term + i, was + i, sizeof(*term)))
			continue;
		if (n > 500) {
			t_write(b, n);
			n = 0;
		}
		if (at != i || i % 40 == 0)
			n += sprintf(b + n, "\033[%d;%dH", i / 40 + 1, i % 40 + 1);
		now = term[i].colours << 1 | term[i].flash;
		if (now != look) {
			n += sprintf(b + n, "\033[0;%s38;5;%d;48;5;%dm", term[i].flash ? "5;" : "",
				colour[term[i].colours >> 4 & 7], colour[term[i].colours & 7]);
			look = now;
		}
		n += utf8(b + n, term[i].code);
		was[i] = term[i];
		at = i + 1;
	}
	if (n)
		t_write(b, n);
}

static void on_size(int s)
{
	term_all = 1;
	signal(SIGWINCH, on_size);
}

static int t_open(void)
{
	struct winsize w;
	int i;

	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row && (w.ws_row < T_ROWS || w.ws_col < 40)) {
		fprintf(stderr, "teletext: the window is %d by %d, and has to be at least 40 by %d\n",
			w.ws_col, w.ws_row, T_ROWS);
		return -1;
	}
	term = malloc(2 * T_ROWS * 40 * sizeof(*term));
	if (!term) {
		fputs("teletext: out of memory\n", stderr);
		return -1;
	}
	was = term + T_ROWS * 40;
	for (i = 0; i < T_ROWS * 40; i++)
		t_put(i % 40, i / 40, ' ', 7, 0, 0);
	term_all = 1;
	signal(SIGWINCH, on_size);
	t_write("\033[?1049h\033[?25l", 14);
	return 0;
}

static void show(void)
{
	if (term)
		t_show();
	else
		g_show();
}

static void mosaic(int x, int y, int h, int code, int separate, int part)
{
	static const unsigned char bit[6] = {1, 2, 4, 8, 16, 64};
	int i, x1, y1, y2, gap = separate ? 1 : 0;

	for (i = 0; i < 6; i++) {
		if (!(code & bit[i]))
			continue;
		x1 = x + (i & 1) * 4;
		y1 = (i / 2) * 4 * h;
		y2 = y1 + 4 * h - gap;
		if (part >= 0) {	/* the upper or the lower half of a high one */
			y1 -= part * CH;
			y2 -= part * CH;
			if (y1 < 0)
				y1 = 0;
			if (y2 > CH)
				y2 = CH;
		}
		if (y2 > y1)
			g_fillbox(x1 + gap, y + y1, 4 - gap, y2 - y1);
	}
}

static void letter(int x, int y, int c, int part)
{
	static const char spots[] = "#$@[\\]^_`{|}~";
	const char *spot = c == 127 ? NULL : strchr(spots, c);
	const unsigned char *f = spot ? national[letters][spot - spots] : font[c - 32];
	unsigned char r[CH];
	int i, k;

	if (c == 127) {
		g_fillbox(x + 1, y + 1, CW - 2, CH - 2);
		return;
	}
	for (i = 0; i < CH; i++) {
		k = part < 0 ? i - 1 : (i + part * CH) / 2 - 1;
		r[i] = k >= 0 && k < 9 ? f[k] : 0;
	}
	g_letter(x, y, r, CW, CH, -1);
}

/* One row. low: it is the lower half of the one above, which has high letters.
 * Returns 1 if it has high letters itself */
static int draw_row(int y, int low)
{
	const unsigned char *s = cell[low ? y - 1 : y];
	int x, c, fg = 7, bg = 0, graph = 0, separate = 0, flash = 0, high = 0, hidden = 0, held = 0;
	int last = 32, lastsep = 0, any = 0, glyph, sep, n, part;

	flashes[y] = 0;
	for (x = 0; x < 40; x++) {
		c = s[x] & 0x7F;
		/* These count from here on */
		switch (c) {
		case 0x09: flash = 0; break;
		case 0x0C: if (high) last = 32; high = 0; break;
		case 0x18: hidden = 1; break;
		case 0x19: separate = 0; break;
		case 0x1A: separate = 1; break;
		case 0x1C: bg = 0; break;
		case 0x1D: bg = fg; break;
		case 0x1E: held = 1; break;
		}
		glyph = c;
		sep = separate;
		if (c < 32) {
			glyph = 32;
			if (held && graph) {
				glyph = last;
				sep = lastsep;
			}
		} else if (graph && (c & 0x20)) {
			last = c;
			lastsep = separate;
		}
		if (term) {
			n = 32;
			if (glyph != 32 && !(hidden && !reveal) && !(low && !high)) {
				if (graph && (glyph & 0x20))
					n = t_mosaic(glyph, high ? low : -1);
				else if (!low)		/* a terminal has no high letters */
					n = t_letter(glyph);
			}
			t_put(x, y, n, fg, bg, flash && n != 32);
			goto after;
		}
		g_colour(bg);
		g_fillbox(x * CW, y * CH, CW, CH);
		if (flash)
			flashes[y] = 1;
		if (glyph != 32 && !(hidden && !reveal) && !(flash && flash_off) && !(low && !high)) {
			part = high ? low : -1;
			g_colour(fg);
			if (graph && (glyph & 0x20))
				mosaic(x * CW, y * CH, high ? 2 : 1, glyph, sep, part);
			else
				letter(x * CW, y * CH, glyph, part);
		}
	after:
		/* And these from the next one on */
		if (c < 8 || (c >= 0x10 && c < 0x18)) {
			if ((c >= 0x10) != graph)
				last = 32;
			graph = c >= 0x10;
			fg = c & 7;
			hidden = 0;
		} else if (c == 0x08)
			flash = 1;
		else if (c == 0x0D) {
			if (!high)
				last = 32;
			high = any = 1;
		} else if (c == 0x1F)
			held = 0;
	}
	n = any && !low && y > 0 && y < ROWS - 1;
	return n;
}

/* The battery in %, with BATTERY_CHARGING, or 0 if not known. Called once a second. The
 * keyboard chip is asked once a minute, and its answer is taken at a later call */
static int battery(time_t now)
{
	static int level, waiting;
	static time_t asked;
	int r;

	if (waiting) {
		r = ioctl(0, PICOIOC_BATTERY, BATTERY_GET);
		if (r != -1) {
			level = (r & (BATTERY_CHARGING - 1)) > 100 ? 0 : r;
			waiting = 0;
		} else if (--waiting == 0)
			level = 0;
	}
	/* The clock can be set back. Sooner while it is not known, as just after power on */
	if (!waiting && (now < asked || now - asked >= (level & (BATTERY_CHARGING - 1) ? 60 : 10))) {
		asked = now;
		if (ioctl(0, PICOIOC_BATTERY, BATTERY_ASK) != -1)
			waiting = 5;
	}
	return level & (BATTERY_CHARGING - 1) ? level : 0;
}

/* Below the page: how strong the Wi-Fi is, how full the battery, and an arrow while something is on its way */
static void icon(void)
{
	static struct wifi_status w;
	static int f = -2, up, power;
	static time_t asked;
	time_t now = time(NULL);
	char s[12], full[8];
	int i, level, left, colour;

	if (f == -2) {
		f = open("/dev/sys", O_RDONLY);
		if (f >= 0)
			fcntl(f, F_SETFD, FD_CLOEXEC);
	}
	if (now != asked) {
		asked = now;
		up = f >= 0 && ioctl(f, PICOIOC_WIFI_STATUS, &w) != -1 && w.state == WIFI_UP;
		power = battery(now);
	}
	left = power & (BATTERY_CHARGING - 1);
	colour = !power ? 4 : power & BATTERY_CHARGING ? 6 : left > 20 ? 2 : left > 10 ? 3 : 1;
	if (power)
		snprintf(full, sizeof(full), "%d%%", left);
	else
		strcpy(full, "?");
	level = !up ? 0 : w.signal >= -60 ? 4 : w.signal >= -70 ? 3 : w.signal >= -78 ? 2 : 1;
	if (term) {
		static const unsigned short block[4] = {0x2582, 0x2584, 0x2586, 0x2588};

		t_text(26, 26, "              ", 7, 0);
		if (fetching || bg_pid > 0)
			t_put(26, 26, 0x2193, 2, 0, 0);
		for (i = 0; i < 4; i++)
			t_put(27 + i, 26, block[i], i >= level ? 4 : level > 2 ? 2 : level == 2 ? 3 : 1, 0, 0);
		if (up)
			snprintf(s, sizeof(s), "%d", (int)w.signal);
		else
			strcpy(s, "off");
		t_text(31, 26, s, up ? 7 : 1, 0);
		t_put(35, 26, 0x2581 + left * 7 / 100, colour, 0, 0);
		t_text(36, 26, full, 7, 0);
		return;
	}
	g_colour(0);
	g_fillbox(208, 310, 112, 10);
	for (i = 0; i < 4; i++) {
		g_colour(i >= level ? 4 : level > 2 ? 2 : level == 2 ? 3 : 1);
		g_fillbox(220 + i * 4, 316 - 2 * i, 3, 2 + 2 * i);
	}
	g_colour(up ? 7 : 1);
	if (up)
		snprintf(s, sizeof(s), "%d", (int)w.signal);
	else
		strcpy(s, "off");
	g_text(238, 310, s);
	g_colour(7);
	g_fillbox(272, 311, 12, 8);
	g_fillbox(284, 313, 2, 4);
	g_text(288, 310, full);
	g_colour(0);
	g_fillbox(273, 312, 10, 6);
	g_colour(colour);
	if (power)
		g_fillbox(274, 313, 1 + left * 7 / 100, 4);
	if (fetching || bg_pid > 0) {
		g_colour(2);
		g_fillbox(213, 310, 3, 4);
		for (i = 0; i < 4; i++)
			g_fillbox(211 + i, 314 + i, 7 - 2 * i, 1);
	}
}

static void header(int number)
{
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	static const char days[] = "SunMonTueWedThuFriSat", months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	char s[48], name[12];
	int i;

	for (i = 0; i < 9 && service[i]; i++)
		name[i] = toupper((unsigned char)service[i]);
	name[i] = 0;
	memset(s, ' ', sizeof(s));
	if (typed[0])
		snprintf(s, 8, " P%-3s   ", typed);
	else if (wanted || target || page)
		snprintf(s, 8, " P%03X   ", wanted ? wanted : target ? target : page);
	else
		memcpy(s, "       ", 8);
	s[7] = number ? 2 : 7;		/* green while it looks for a page */
	snprintf(s + 8, 33, "%-8.8s %03X %.3s %02d %.3s\003%02d:%02d/%02d", name, number ? number : page ? page : 0x100,
		days + 3 * tm->tm_wday, tm->tm_mday, months + 3 * tm->tm_mon, tm->tm_hour, tm->tm_min, tm->tm_sec);
	memset(cell[0], ' ', 40);
	for (i = 0; i < 40 && s[i]; i++)
		cell[0][i] = s[i];
	draw_row(0, 0);
	icon();
}

/* The keys: the letter after a ~ is one, and inverse. Room for 26, then comes icon() */
static void keys(const char *s)
{
	char c[2] = {0, 0};
	int x = 0, inverse;

	for (; *s; s++, x += 8) {
		inverse = *s == '~';
		if (inverse)
			s++;
		c[0] = *s;
		if (term) {
			t_text(x / 8, 26, c, inverse ? 0 : 6, inverse ? 6 : 0);
			continue;
		}
		g_colour(6);
		if (inverse) {
			g_fillbox(x, 309, 8, 10);
			g_colour(0);
		}
		g_text(x, 310, c);
	}
}

/* The two lines below the page are ours */
static void status(void)
{
	char s[48];

	if (term) {
		memset(s, ' ', 40);
		s[40] = 0;
		t_text(0, 25, s, 7, 0);
		t_text(0, 26, s, 7, 0);
	} else {
		g_colour(0);
		g_fillbox(0, ROWS * CH, 320, 320 - ROWS * CH);
	}
	if (!term)
		g_colour(6);
	keys(helping ? "any key: back" : numbers ? "Enter ~Help ~Pages:back ~Quit" : listing ? "Arrows Enter ~Help ~Quit"
		: "~F~1-~F~4 ~Help ~Pages ~Serv ~Quit");
	if (!term)
		g_colour(6);
	if (message[0] && term)
		t_text(0, 25, message, 6, 0);
	else if (message[0])
		g_text(0, 301, message);
	else {
		if (!helping && (listing || numbers || subs > 1)) {
			if (listing)
				snprintf(s, sizeof(s), "%d/%d", picked / MENU_ROWS + 1, (SERVICES - 1) / MENU_ROWS + 1);
			else if (numbers)
				snprintf(s, sizeof(s), "%d/%d", numbers, nshown ? (nshown - 1) / PER_PART + 1 : 1);
			else
				snprintf(s, sizeof(s), "%d/%d%s", sub + 1, subs, hold ? " FROZEN" : "");
			if (term)
				t_text(40 - (int)strlen(s), 25, s, 3, 0);
			else {
				g_colour(3);
				g_text(320 - 8 * (int)strlen(s), 301, s);
			}
		}
	}
	icon();
}

/* The bar on the list of numbers */
static void bar(void)
{
	char s[8];
	int i, k = chosen % PER_PART, x = (k % PER_ROW * 8 + 1) * CW, y = (3 + k / PER_ROW) * CH;

	snprintf(s, sizeof(s), "%03X", pages[shown[chosen]].page);
	if (term) {
		t_bar(x / CW, y / CH, 3);
		return;
	}
	g_colour(7);
	g_fillbox(x - 4, y, 3 * CW + 4, CH);
	g_colour(0);
	for (i = 0; i < 3; i++)
		letter(x + i * CW, y, s[i], -1);
}

/* And the one on the list of services */
static void menu_bar(void)
{
	const char *s = services[picked].name;
	int x = 16, y = (3 + picked % MENU_ROWS) * CH;

	if (term) {
		t_bar(2, y / CH, 10);
		return;
	}
	g_colour(7);
	g_fillbox(x - 4, y, 10 * CW + 4, CH);
	g_colour(0);
	for (; *s; s++, x += CW)
		letter(x, y, *s, -1);
}

/* The key of a television for those who sit far away: half of the rows below the header,
 * each line twice */
static void enlarge(void)
{
	unsigned char *top = g_.pixels + CH * G_STRIDE;
	int y, lines = (ROWS - 1) * CH, from = zoom == 2 ? lines / 2 : 0;

	if (from)
		for (y = 0; y < lines; y++)
			memmove(top + y * G_STRIDE, top + (from + y / 2) * G_STRIDE, G_STRIDE);
	else
		for (y = lines - 1; y >= 0; y--)
			memmove(top + y * G_STRIDE, top + y / 2 * G_STRIDE, G_STRIDE);
	g_all();
}

static void draw(int only_flashing)
{
	int y, low = 0, next, big = zoom && !term && !numbers && !listing && !helping;

	for (y = 1; y < ROWS; y++) {
		if (only_flashing && !big && !flashes[y]) {
			/* a high row draws two: keep in step with it */
			next = !low && y < ROWS - 1 && memchr(cell[y], 0x0D, 40) != NULL;
			low = next;
			continue;
		}
		low = draw_row(y, low);
	}
	if (big)
		enlarge();
	if (!only_flashing) {
		if (helping)
			;
		else if (numbers && nshown)
			bar();
		else if (listing)
			menu_bar();
		header(0);
		status();
	}
	show();
}

/* ---- pages ---- */

static int hex3(const char *s)
{
	int i, v = 0;

	for (i = 0; i < 3; i++) {
		if (!isxdigit((unsigned char)s[i]))
			return -1;
		v = v * 16 + (isdigit((unsigned char)s[i]) ? s[i] - '0' : tolower((unsigned char)s[i]) - 'a' + 10);
	}
	return v >= 0x100 && v < 0x900 ? v : -1;
}

/* A key for the number of a page: 0 not one, 1 it goes on, else the number */
static int digit(int c)
{
	int n = strlen(typed);

	if (c < 0 || c > 127 || !(n ? isxdigit(c) : c >= '1' && c <= '8'))
		return 0;
	typed[n] = toupper(c);
	typed[n + 1] = 0;
	if (n < 2)
		return 1;
	n = hex3(typed);
	typed[0] = 0;
	return n;
}

/* Backspace takes back a digit, if there is one */
static int rubbed(int c)
{
	int n = strlen(typed);

	if ((c != 8 && c != 127) || !n)
		return 0;
	typed[n - 1] = 0;
	return 1;
}

/* P100-Index.tti, p134.tti: the number of the page, or -1 */
static int number_of(const char *path)
{
	const char *b = strrchr(path, '/');
	size_t n = strlen(path);

	b = b ? b + 1 : path;
	if (n < 4 || strcasecmp(path + n - 4, ".tti"))
		return -1;
	if (*b == 'P' || *b == 'p')
		b++;
	return hex3(b);
}

static int find(int n)
{
	int i;

	for (i = 0; i < npages; i++)
		if (pages[i].page == n)
			return i;
	return -1;
}

/* Lay out part n of the file */
static void part(int n)
{
	char *p = text, *end = text + textlen, *e, *q;
	int at = -1, row, x, c, i;

	memset(cell, ' ', sizeof(cell));
	memset(links, 0, sizeof(links));
	seconds = 15;
	letters = forced < 0 ? 0 : forced;
	near[0] = near[1] = 0;
	while (p < end) {
		e = memchr(p, '\n', end - p);
		if (!e)
			e = end;
		if (e - p > 3 && p[2] == ',') {
			if (!memcmp(p, "PN", 2))
				at++;
			if (at == n || (at < 0 && (!memcmp(p, "CT", 2) || !memcmp(p, "PS", 2)))) {
				if (!memcmp(p, "OL,", 3)) {
					row = strtol(p + 3, &q, 10);
					if (q < e && *q == ',' && row > 0 && row < ROWS) {
						for (q++, x = 0; q < e && x < 40; x++) {
							c = (unsigned char)*q++;
							if (c == '\r')
								break;
							if (c == 27 && q < e)
								c = (unsigned char)*q++ & 0x1F;
							cell[row][x] = c & 0x7F;
						}
					}
				} else if (!memcmp(p, "FL,", 3)) {
					q = p + 2;
					for (i = 0; i < 6 && q < e && *q == ','; i++) {
						if (e - q > 3 && (c = hex3(q + 1)) > 0 && (c & 0xFF) != 0xFF)
							links[i] = c;
						for (q++; q < e && *q != ','; q++);
					}
				} else if (!memcmp(p, "PS,", 3)) {
					c = strtol(p + 3, NULL, 16);
					c = (c >> 9 & 1) | (c >> 7 & 2) | (c >> 5 & 4);
					if (forced < 0 && c < 7)
						letters = c;
				} else if (!memcmp(p, "NX,", 3)) {	/* ours, see get_nos() */
					near[0] = hex3(p + 3);
					near[1] = hex3(p + 7);
				} else if (!memcmp(p, "CT,", 3)) {
					seconds = strtol(p + 3, &q, 10);
					if (q + 1 < e && q[1] != 'T')
						seconds *= 15;	/* in rounds, not in seconds */
					if (seconds < 5)
						seconds = 5;
				}
			}
		}
		p = e + 1;
	}
	time(&turned);
}

static int load(const char *file)
{
	struct stat st;
	int f = open(file, O_RDONLY), n;
	long got = 0;
	char *new, *p, *e;

	if (f < 0)
		return -1;
	if (fstat(f, &st) || st.st_size < 1 || st.st_size > MAXFILE) {
		close(f);
		errno = EFBIG;
		return -1;
	}
	free(text);
	text = NULL;
	textlen = subs = 0;
	if (!(new = malloc(st.st_size + 1))) {
		close(f);
		return -1;
	}
	while (got < st.st_size && (n = read(f, new + got, st.st_size - got)) > 0)
		got += n;
	close(f);
	new[got] = 0;
	text = new;
	textlen = got;
	for (p = text; p < text + got; p = e + 1) {
		if (!memcmp(p, "PN,", 3))
			subs++;
		if (!(e = memchr(p, '\n', text + got - p)))
			break;
	}
	return subs ? 0 : -1;
}

/* ---- the internet ---- */

static int key(int tenths);

enum { NONE = -1, UP = 256, DOWN, RIGHT, LEFT, HOME, F1, F2, F3, F4, PGUP, PGDN };

/* The keys that end a search, and are then done */
static int leaves(int k, int looking)
{
	if (k == 's')
		return 1;
	if (!looking)
		return 0;
	return k == 'p' || k == 'h' || k == 'i' || k == '\t' || k == HOME || (page && ((k >= F1 && k <= F4 && links[k - F1])
		|| ((k == 8 || k == 127) && nback)));
}

static int start(const char *url, const char *part_file)
{
	int f, pid = fork();

	if (pid == 0) {
		signal(SIGINT, SIG_IGN);
		f = open("/dev/null", O_RDWR);
		dup2(f, 0);
		dup2(f, 1);
		dup2(f, 2);
		if (f > 2)
			close(f);
		execlp("curl", "curl", "-s", "-f", "-L", "-o", part_file, url, (char *)NULL);
		_exit(127);
	}
	return pid;
}

/* 1 while it runs. FUZIX up to 1.13 says -1 and EINTR for not yet, and not 0 */
static int runs(int pid, int *st)
{
	int k = waitpid(pid, st, WNOHANG);

	return k == 0 || (k == -1 && errno == EINTR);
}

static void bg_end(void)
{
	char name[110];
	int st;

	if (bg_pid <= 0)
		return;
	kill(bg_pid, SIGTERM);
	while (waitpid(bg_pid, &st, 0) == -1 && errno == EINTR);
	bg_pid = 0;
	snprintf(name, sizeof(name), "%s.p%d", bg_file, me);
	unlink(name);
	snprintf(name, sizeof(name), "%s.p%d.p%d.nos", bg_file, me, me);
	unlink(name);
	snprintf(name, sizeof(name), "%s.p%d.p%d.raw", bg_file, me, me);
	unlink(name);
}

/* curl brings it into file. 0: done, 1: stopped with a key, 2: error, message tells */
static int get(const char *url, const char *file, int looking)
{
	char part_file[290];
	int pid, st, i = 0, k, n;

	if (quiet) {
		pid = start(url, file);
		while (waitpid(pid, &st, 0) == -1 && errno == EINTR);
		quiet_error = pid > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : 1;
		return quiet_error ? 2 : 0;
	}
	snprintf(part_file, sizeof(part_file), "%s.p%d", file, me);
	if (bg_pid > 0 && !strcmp(file, bg_file)) {
		pid = bg_pid;		/* it is on its way already */
		bg_pid = 0;
	} else {
		bg_end();
		pid = start(url, part_file);
	}
	if (pid == -1) {
		strcpy(message, "No memory to fetch it");
		return 2;
	}
	fetching = 1;
	while (runs(pid, &st)) {
		if (npages) {		/* the numbers go round, as they did */
			for (k = 0; k < 7; k++)
				i = (i + 1) % npages;
			header(pages[i].page);
		} else
			header(0x100 + (i = (i + 7) % 10) * 0x11 % 0x99);
		show();
		k = key(1);
		if (rubbed(k))
			continue;
		n = digit(k);
		if (n > 1)
			wanted = n;		/* without the list it has to wait */
		if (leaves(k, looking))
			pushed = k;
		if (k == 'q' || k == 27 || stop || pushed || (n > 1 && looking)) {
			fetching = 0;
			if (looking && !nos && (pushed == 'p' || pushed == 'h')) {
				strcpy(bg_file, file);	/* it goes on behind the list */
				bg_at = find(target);
				bg_pid = pid;
				return 1;
			}
			kill(pid, SIGTERM);
			waitpid(pid, &st, 0);
			unlink(part_file);
			if (!wanted && !pushed)
				strcpy(message, "Stopped");
			return 1;
		}
	}
	fetching = 0;
	if (WIFEXITED(st) && WEXITSTATUS(st) == 0 && rename(part_file, file) == 0)
		return 0;
	unlink(part_file);
	st = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	if (st == 6 || st == 7)
		strcpy(message, "No network, or no answer");
	else if (st == 22)
		strcpy(message, looking ? "The page is not there any more" : "No such service, or asked too often");
	else if (st == 60)
		strcpy(message, "Bad certificate. Is the clock right?");
	else if (st == 23)
		strcpy(message, "/tmp is full");
	else
		snprintf(message, sizeof(message), "curl: error %d", st);
	return 2;
}

/* A page of NOS Teletekst: 25 rows of 40 without ends, and each part on its own.
 * It becomes a file like the others */
static int get_nos(int n, const char *file)
{
	char name[270], raw[270], url[80], *b, *p, *q;
	int r = 0, k, i, x, len, more = 1, prev, next;
	FILE *in, *out;

	snprintf(name, sizeof(name), "%s.p%d.nos", file, me);
	snprintf(raw, sizeof(raw), "%s.p%d.raw", file, me);
	if (!(b = malloc(4000)))
		return 2;
	if (!(out = fopen(name, "w"))) {
		free(b);
		return 2;
	}
	for (k = 1; more && k < 30; k++) {
		snprintf(url, sizeof(url), "%s%03X-%d", repo, n, k);
		if ((r = get(url, raw, 1)) != 0)
			break;
		len = 0;
		if ((in = fopen(raw, "r"))) {
			len = fread(b, 1, 3999, in);
			fclose(in);
		}
		b[len] = 0;
		unlink(raw);
		for (p = b; p < b + len && memcmp(p, "<pre>", 5); p++);
		if (p + 5 + 1000 > b + len) {
			strcpy(message, "This page cannot be read");
			r = 2;
			break;
		}
		*p = 0;
		more = strstr(b, "pn=ns") != NULL;
		prev = (q = strstr(b, "pn=p_")) ? hex3(q + 5) : -1;
		next = (q = strstr(b, "pn=n_")) ? hex3(q + 5) : -1;
		fprintf(out, "PN,%03X%02d\nCT,15,T\nNX,%03X,%03X\n", n, k, prev < 0 ? 0 : prev, next < 0 ? 0 : next);
		for (q = b, i = 0; i < 4 && (q = strstr(q, "ftl=")); i++, q += 4)
			fprintf(out, "%s%.3s", i ? "," : "FL,", q + 4);
		if (i)
			putc('\n', out);
		for (p += 5, i = 0; i < 25; i++) {
			fprintf(out, "OL,%d,", i);
			for (x = 0; x < 40; x++, p++) {
				if (*p >= 0 && *p < 32)
					putc(27, out);
				putc(*p >= 0 && *p < 32 ? *p + 64 : *p, out);
			}
			putc('\n', out);
		}
	}
	free(b);
	if (r == 2 && k > 1) {		/* some parts are better than none */
		message[0] = 0;
		r = 0;
	}
	if (fclose(out)) {
		strcpy(message, "/tmp is full");
		r = 2;
	}
	if (r == 0 && rename(name, file) == 0)
		return 0;
	unlink(name);
	return r ? r : 2;
}

static int is_old(const char *file, long limit)
{
	struct stat st;
	time_t now = time(NULL);

	return stat(file, &st) || now - st.st_mtime > limit || now < st.st_mtime - 60;
}

static int by_page(const void *a, const void *b)
{
	const struct entry *x = a, *y = b;

	return x->page != y->page ? x->page - y->page : strcmp(x->path, y->path);
}

/* names: each with a 0 at its end */
static int make_index(char *names, long len)
{
	char *p;
	int n = 0, v, i, j;

	for (p = names; p < names + len; p += strlen(p) + 1)
		if (number_of(p) > 0)
			n++;
	free(pages);
	free(paths);
	paths = names;
	npages = 0;
	if (!(pages = malloc((n + 1) * sizeof(*pages))))
		return -1;
	for (p = names; p < names + len; p += strlen(p) + 1)
		if ((v = number_of(p)) > 0) {
			pages[npages].page = v;
			pages[npages++].path = p;
		}
	qsort(pages, npages, sizeof(*pages), by_page);
	for (i = j = 0; i < npages; i++)	/* the first of two with one number */
		if (!i || pages[i].page != pages[j - 1].page)
			pages[j++] = pages[i];
	npages = j;
	return npages ? 0 : -1;
}

/* The list of files, JSON from GitHub or XML from Subversion: only the names are wanted */
static int index_of_repo(int again)
{
	int svn = !strncmp(repo, "https:", 6), own = strcspn(repo, ":");
	const char *want = svn ? "<file name=" : "\"path\":";
	char file[80], url[260], *names, *new;
	FILE *f;
	long len = 0, size = 2000;
	int c, r, m = 0;

	snprintf(file, sizeof(file), CACHE "/%s.index", service);
	if (again || is_old(file, OLD_INDEX)) {
		if (svn)
			snprintf(url, sizeof(url), "%s", repo);
		else
			snprintf(url, sizeof(url), "https://api.github.com/repos/%.*s/git/trees/HEAD%s?recursive=1",
				own, repo, repo + own);
		r = get(url, file, 0);
		if (r == 1)
			return -1;
	}
	if (!(f = fopen(file, "r")))
		return -1;		/* get() has said why */
	if (!(names = malloc(size))) {
		fclose(f);
		return -1;
	}
	while ((c = getc(f)) != EOF) {
		if (c != want[m]) {
			m = c == want[0];
			continue;
		}
		if (want[++m])
			continue;
		m = 0;
		while ((c = getc(f)) == ' ');
		if (c != '"')
			continue;
		while ((c = getc(f)) != EOF && c != '"') {
			if (len + 2 >= size) {
				if (!(new = realloc(names, size += 2000)))
					break;
				names = new;
			}
			names[len++] = c;
		}
		names[len++] = 0;
		if (c != '"')
			break;
	}
	fclose(f);
	if (make_index(names, len)) {
		unlink(file);
		if (!message[0])
			strcpy(message, "No pages found there");
		return -1;
	}
	return 0;
}

/* All numbers there can be */
static int index_of_nos(void)
{
	int i;

	free(pages);
	free(paths);
	paths = NULL;
	npages = 0;
	if (!(pages = malloc(800 * sizeof(*pages)))) {
		strcpy(message, "Out of memory");
		return -1;
	}
	for (i = 100; i < 900; i++) {
		pages[npages].page = (i / 100) << 8 | (i / 10 % 10) << 4 | i % 10;
		pages[npages++].path = NULL;
	}
	return 0;
}

static int index_of_folder(void)
{
	DIR *d = opendir(folder);
	struct dirent *e;
	char *names = NULL, *new;
	long len = 0, n;

	if (!d) {
		snprintf(message, sizeof(message), "%.24s: %s", folder, strerror(errno));
		return -1;
	}
	while ((e = readdir(d))) {
		if (number_of(e->d_name) < 0)
			continue;
		n = strlen(e->d_name) + 1;
		if (!(new = realloc(names, len + n)))
			break;
		names = new;
		memcpy(names + len, e->d_name, n);
		len += n;
	}
	closedir(d);
	if (!names || make_index(names, len)) {
		strcpy(message, "No pages (P100.tti) in there");
		return -1;
	}
	return 0;
}

static void url_of(int i, char *url, int size)
{
	int n = strcspn(repo, ":");
	const char *p;
	char *q = url;

	if (nos) {
		*url = 0;
		return;
	}
	if (!strncmp(repo, "https:", 6))
		q += sprintf(url, "%s", repo);
	else
		q += sprintf(url, "https://raw.githubusercontent.com/%.*s/HEAD/%s%s", n, repo,
			repo[n] ? repo + n + 1 : "", repo[n] ? "/" : "");
	for (p = pages[i].path; *p && q < url + size - 4; p++)
		if (isalnum((unsigned char)*p) || strchr("/-_.~", *p))
			*q++ = *p;
		else
			q += sprintf(q, "%%%02X", (unsigned char)*p);
	*q = 0;
}

/* Without a list, only the pages that others name are worth a try */
static void learn(int n)
{
	int i = n > 0 ? find(n) : -1;

	if (i >= 0 && pages[i].have == -2)
		pages[i].have = 0;
}

static void learn_from(const char *file)
{
	char s[80], *p;
	FILE *f = fopen(file, "r");

	if (!f)
		return;
	while (fgets(s, sizeof(s), f))
		if (!memcmp(s, "NX,", 3) || !memcmp(s, "FL,", 3))
			for (p = s + 2; p && *p == ','; p = strchr(p + 1, ','))
				learn(hex3(p + 1));
	fclose(f);
}

/* Which service we show, so that another teletext leaves its pages alone */
static void in_use(const char *name)
{
	char file[40];
	int f;

	snprintf(file, sizeof(file), CACHE "/.use%d", me);
	if (!name) {
		unlink(file);
		return;
	}
	if ((f = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
		write(f, name, strlen(name));
		close(f);
	}
}

/* Is this file of a service that another one shows? */
static int used_by_other(const char *file)
{
	static char names[4][40];
	static int n = -1;
	char path[80];
	DIR *d;
	struct dirent *e;
	int i, f, k, pid;

	if (!file) {			/* find out */
		n = 0;
		if (!(d = opendir(CACHE)))
			return 0;
		while ((e = readdir(d)))
			if (!strncmp(e->d_name, ".use", 4) && (pid = atoi(e->d_name + 4)) != me) {
				snprintf(path, sizeof(path), CACHE "/%s", e->d_name);
				if (kill(pid, 0) == -1 && errno == ESRCH)
					unlink(path);
				else if (n < 4 && (f = open(path, O_RDONLY)) >= 0) {
					k = read(f, names[n], 39);
					close(f);
					if (k > 0)
						names[n++][k] = 0;
				}
			}
		closedir(d);
		return 0;
	}
	for (i = 0; i < n; i++) {
		k = strlen(names[i]);
		if (!strncmp(file, names[i], k) && (file[k] == '-' || file[k] == '.'))
			return 1;
	}
	return 0;
}

/* What is in /tmp of this service, from before */
static void what_is_here(void)
{
	char name[260];
	DIR *d;
	struct dirent *e;
	int i, len = strlen(service);
	struct stat sb;
	int ours, pass, k;
	char *part;

	bg_next = bg_fails = 0;
	for (i = 0; i < npages; i++) {
		pages[i].have = nos ? -2 : !repo[0];
		pages[i].parts = 0;
	}
	if (!repo[0])
		return;
	in_use(service);
	used_by_other(NULL);
	/* Count all, and if that is much the pages of other services have to go */
	for (pass = 0; pass < 2; pass++) {
		if (!(d = opendir(CACHE)))
			return;
		if (!pass)
			bg_bytes = 0;
		while ((e = readdir(d))) {
			snprintf(name, sizeof(name), CACHE "/%s", e->d_name);
			if (e->d_name[0] == '.' || stat(name, &sb))
				continue;
			if ((part = strstr(e->d_name, ".p")) && isdigit((unsigned char)part[2])) {
				k = atoi(part + 2);	/* half a page, of one that was stopped? */
				if (!pass && k != me && kill(k, 0) == -1 && errno == ESRCH)
					unlink(name);
				continue;
			}
			ours = !strncmp(e->d_name, service, len) && (e->d_name[len] == '-' || e->d_name[len] == '.');
			if (pass) {
				if (!ours && !used_by_other(e->d_name) && unlink(name) == 0)
					bg_bytes -= sb.st_size;
				continue;
			}
			bg_bytes += sb.st_size;
			if (ours && e->d_name[len] == '-' && strlen(e->d_name) == len + 4
				&& (i = find(hex3(e->d_name + len + 1))) >= 0) {
				pages[i].have = 1;
				if (nos)
					learn_from(name);
			}
		}
		closedir(d);
		if (bg_bytes < COLLECT / 2)
			break;
	}
}

static int missing(int n)
{
	int i = n > 0 ? find(n) : -1;

	return i >= 0 && !pages[i].have ? i : -1;
}

/* Collect pages while there is nothing else to do: the coloured ones first, then the
 * next few. Returns 1 when one more has come */
static int collect(void)
{
	char url[420], name[90];
	struct stat sb;
	int st, i, k, at;

	if (listing || !repo[0] || !npages)
		return 0;
	if (bg_pid > 0) {
		if (runs(bg_pid, &st))
			return 0;
		bg_pid = 0;
		time(&bg_next);
		bg_next++;
		snprintf(name, sizeof(name), "%s.p%d", bg_file, me);
		if (WIFEXITED(st) && WEXITSTATUS(st) == 0 && stat(name, &sb) == 0 && rename(name, bg_file) == 0) {
			bg_fails = 0;
			pages[bg_at].parts = 0;
			if (pages[bg_at].have > 0) {	/* it was here, and this one is newer */
				if (pages[bg_at].page == page && load(bg_file) == 0) {
					if (sub >= subs)
						sub = 0;
					if (!numbers && !helping) {
						part(sub);
						draw(0);
					}
				}
				return 0;
			}
			bg_bytes += sb.st_size;
			pages[bg_at].have = 1;
			if (nos)
				learn_from(bg_file);
			return 1;
		}
		unlink(name);
		st = WIFEXITED(st) ? WEXITSTATUS(st) : 0;
		if (pages[bg_at].have > 0)
			bg_next += 60;		/* keep the old one */
		else if (st == 22)
			pages[bg_at].have = -1;
		else if (st == 23)
			bg_bytes = COLLECT;
		else			/* the network: longer and longer */
			bg_next += ++bg_fails < 10 ? 5 * bg_fails : 60;
		return 0;
	}
	if (time(NULL) < bg_next)
		return 0;
	i = missing(pending);
	at = page ? find(page) : -1;		/* is the one on show old? */
	if (i < 0 && at >= 0 && pages[at].have > 0) {
		snprintf(bg_file, sizeof(bg_file), CACHE "/%s-%03X", service, page);
		if (is_old(bg_file, OLD_PAGE))
			i = at;
	}
	if (i < 0 && bg_bytes >= COLLECT) {
		bg_next = time(NULL) + 60;
		return 0;
	}
	for (k = 0; i < 0 && k < 4; k++)
		i = missing(links[k]);
	for (k = 1; i < 0 && k <= AHEAD && k <= npages; k++)
		if (!pages[(at + k + npages) % npages].have)
			i = (at + k + npages) % npages;
	if (i < 0)
		return 0;			/* until another page is read */
	bg_at = i;
	snprintf(bg_file, sizeof(bg_file), CACHE "/%s-%03X", service, pages[i].page);
	snprintf(name, sizeof(name), "%s.p%d", bg_file, me);
	url_of(i, url, sizeof(url));
	if (nos) {
		bg_pid = fork();	/* a page is made of several there */
		if (bg_pid == 0) {
			signal(SIGINT, SIG_IGN);
			signal(SIGTERM, SIG_DFL);
			signal(SIGHUP, SIG_DFL);
			quiet = 1;
			bg_pid = 0;
			i = get_nos(pages[bg_at].page, name);
			_exit(i ? quiet_error ? quiet_error : 1 : 0);
		}
	} else
		bg_pid = start(url, name);
	if (bg_pid < 0) {
		bg_pid = 0;
		bg_next = time(NULL) + 30;
	}
	return 0;
}

/* Go to page n. how: 0 as asked for, 1 back to one from before, 2 fetch it again */
static void go1(int n, int how)
{
	char file[260], url[420];
	int i = find(n), r = 0;

	message[0] = typed[0] = 0;
	if (i < 0 && !nos) {
		snprintf(message, sizeof(message), "There is no page %03X", n);
		draw(0);
		return;
	}
	if (repo[0]) {
		snprintf(file, sizeof(file), CACHE "/%s-%03X", service, n);
		if (is_old(file, OLD_PAGE))
			bg_next = 0;		/* show it, and collect() looks for a newer one */
		if (how == 2 || access(file, 0)) {
			url_of(i, url, sizeof(url));
			target = n;
			r = nos && !(bg_pid > 0 && !strcmp(file, bg_file)) ? get_nos(n, file) : get(url, file, 1);
			target = 0;
		}
	} else
		snprintf(file, sizeof(file), "%s/%s", folder, pages[i].path);
	if (r == 1) {			/* stay where we are */
		if (pushed == 'p' || pushed == 'h')
			pending = n;
		draw(0);
		return;
	}
	if (load(file)) {
		if (!message[0])
			strcpy(message, "This page cannot be read");
		if (!text) {
			page = n;		/* so that u tries it again */
			numbers = 0;
			subs = 0;
			memset(cell, ' ', sizeof(cell));
		}
		draw(0);
		return;
	}
	if (how == 0 && page && page != n) {
		if (nback == 16)
			memmove(back, back + 1, 15 * sizeof(int)), nback--;
		back[nback++] = page;
	}
	if (i >= 0) {
		pages[i].have = 2;
		pages[i].parts = subs > 255 ? 255 : subs;
	}
	if (nos)
		learn_from(file);
	page = n;
	sub = 0;
	reveal = hold = numbers = zoom = 0;
	part(0);
	draw(0);
}

static void go(int n, int how)
{
	pending = 0;
	go1(n, how);
	while (wanted && !stop) {
		n = wanted;
		wanted = 0;
		go1(n, 0);
	}
}

static void turn(int by)
{
	if (subs < 2) {
		time(&turned);
		return;
	}
	sub = (sub + by + subs) % subs;
	message[0] = 0;
	reveal = 0;
	part(sub);
	draw(0);
}

static void put(int row, int x, const char *s)
{
	while (*s && x < 40)
		cell[row][x++] = *s++;
}

/* The pages that are here, those that were read in green. at: the bar goes to this page */
/* How many parts a page has that is here */
static int parts_of(struct entry *e)
{
	char file[260], b[512];
	int f, i, n, at = 0, count = 0;

	if (e->parts)
		return e->parts;
	if (repo[0])
		snprintf(file, sizeof(file), CACHE "/%s-%03X", service, e->page);
	else
		snprintf(file, sizeof(file), "%s/%s", folder, e->path);
	if ((f = open(file, O_RDONLY)) < 0)
		return 1;
	while ((n = read(f, b, sizeof(b))) > 0)
		for (i = 0; i < n; i++)		/* at: how much of PN, is there, -1 further on in a line */
			if (b[i] == '\n')
				at = 0;
			else if (at >= 0 && b[i] == "PN,"[at]) {
				if (++at == 3) {
					count++;
					at = -1;
				}
			} else
				at = -1;
	close(f);
	return e->parts = count < 1 ? 1 : count > 255 ? 255 : count;
}

static void show_numbers(int at)
{
	char s[48];
	int i, k, n;

	if (!npages) {
		strcpy(message, "This service has no list of pages");
		draw(0);
		return;
	}
	free(shown);
	if (!(shown = malloc(npages * sizeof(*shown)))) {
		numbers = nshown = 0;
		return;
	}
	for (i = nshown = chosen = 0; i < npages; i++)
		if (pages[i].have > 0) {
			if (pages[i].page <= at)
				chosen = nshown;
			shown[nshown++] = i;
		}
	numbers = chosen / PER_PART + 1;
	letters = 0;
	message[0] = 0;
	memset(cell, ' ', sizeof(cell));
	if (nos)
		snprintf(s, sizeof(s), "\004\035\007%d here", nshown);
	else
		snprintf(s, sizeof(s), "\004\035\007%d of %d here", nshown, npages);
	put(1, 0, s);
	if (repo[0])
		put(1, 20, "\007unread\002read\003current");
	for (k = 0, i = (numbers - 1) * PER_PART; k < PER_PART && i < nshown; k++, i++) {
		at = pages[shown[i]].page;
		n = parts_of(&pages[shown[i]]);
		snprintf(s, sizeof(s), n > 1 ? "%c%03X/%d" : "%c%03X", at == page ? 3 : pages[shown[i]].have == 2 ? 2 : 7, at, n);
		put(3 + k / PER_ROW, k % PER_ROW * 8, s);
	}
	draw(0);
}

static void choose_number(int to)
{
	if (to < 0 || to >= nshown)
		return;
	chosen = to;
	if (chosen / PER_PART + 1 != numbers)
		show_numbers(pages[shown[to]].page);
	else {
		message[0] = 0;
		draw(0);
	}
}

static void back_to_page(void)
{
	numbers = 0;
	message[0] = 0;
	memset(cell, ' ', sizeof(cell));
	if (text)
		part(sub);
	draw(0);
	if (pending)			/* on with the search */
		go(pending, 0);
}

static void help(void)
{
	static const char *const text[] = {
		"1 2 3\0a page, letters too: 10A",
		"left right\0the page before, after",
		"up down\0parts of a page. space: next",
		"F1 to F4\0\001red \002green \003yellow \004blue",
		"Tab\0page 100",
		"backspace\0a digit less, or page before",
		"p\0pages here. 101/3: 3 parts",
		"s\0services",
		"r\0reveal what is hidden",
		"z\0bigger: top, bottom, normal",
		"f\0freeze: parts do not change",
		"u\0update this page now",
		"h\0this help",
		"q\0quit, or stop a search",
	};
	int i;

	helping = 1;
	letters = 0;
	message[0] = 0;
	memset(cell, ' ', sizeof(cell));
	put(1, 0, "\004\035\007Help");
	for (i = 0; i < (int)(sizeof(text) / sizeof(text[0])); i++) {
		cell[3 + i][0] = 3;
		put(3 + i, 1, text[i]);
		cell[3 + i][11] = 7;
		put(3 + i, 12, text[i] + strlen(text[i]) + 1);
	}
	put(18, 0, "\006List of pages");
	put(19, 0, "\007 white: here\002green: read\003yellow: this");
	put(21, 0, "\006Below the page, on the right");
	put(22, 0, "\007 strength of the Wi-Fi, and a green");
	put(23, 0, "\007 arrow while a page is coming");
	draw(0);
}

/* The list of services is a page too */
static void menu(void)
{
	char s[48];
	int i, k;

	if (!services[picked].name)
		picked++;

	bg_end();
	pending = 0;
	listing = 1;
	pushed = 0;
	numbers = 0;
	page = 0;
	subs = 0;
	typed[0] = 0;
	strcpy(service, "teletext");
	memset(cell, ' ', sizeof(cell));
	letters = 0;
	put(1, 0, "\004\035\007Teletext services");
	for (k = 0, i = picked / MENU_ROWS * MENU_ROWS; k < MENU_ROWS && i < SERVICES; k++, i++) {
		if (services[i].name)
			snprintf(s, sizeof(s), " \007%-10s\006%s", services[i].name, services[i].about);
		else
			snprintf(s, sizeof(s), "\003%s", services[i].about);
		put(3 + k, 0, s);
	}
	put(24, 0, "\002The pages belong to their writers");
	draw(0);
}

/* Move the bar by that many, over the headings */
static void pick(int by)
{
	int to = picked + by, step = by < 0 ? -1 : 1;

	if (to < 0)
		to = 0;
	if (to >= SERVICES)
		to = SERVICES - 1;
	if (!services[to].name)
		to += step;
	if (to < 0 || !services[to].name)
		to = 1;
	message[0] = 0;
	picked = to;
	menu();
}

static int choose(const char *name)
{
	struct stat st;
	const char *s;
	int i;

	bg_end();
	repo[0] = folder[0] = message[0] = 0;
	forced = -1;
	nos = letters = 0;
	npages = nback = page = subs = listing = wanted = numbers = pending = 0;
	typed[0] = 0;
	free(text);
	text = NULL;
	memset(cell, ' ', sizeof(cell));
	for (i = 0; i < SERVICES; i++)
		if (services[i].name && !strcasecmp(name, services[i].name)) {
			strcpy(service, services[i].name);
			strcpy(repo, services[i].repo);
			forced = services[i].set;
			nos = !strcmp(service, "nos");
			picked = i;
		}
	if (!repo[0]) {
		s = strrchr(name, '/');
		snprintf(service, sizeof(service), "%s", s && s[1] ? s + 1 : name);
		if (stat(name, &st) == 0 && S_ISDIR(st.st_mode))
			snprintf(folder, sizeof(folder), "%s", name);
		else if (s && s != name && s[1] && strlen(name) < sizeof(repo) && strspn(name,
			"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_./") == strlen(name))
			strcpy(repo, name);
		else {
			snprintf(message, sizeof(message), "%.20s: no such service", name);
			return -1;
		}
	}
	draw(0);
	i = nos ? index_of_nos() : folder[0] ? index_of_folder() : index_of_repo(0);
	if (!i)
		what_is_here();
	return i;
}

static void first_page(int n)
{
	if (wanted) {
		n = wanted;
		wanted = 0;
	} else if (!nos && find(n) < 0)
		n = pages[0].page;
	go(n, 0);
}

/* ---- the keyboard ---- */

static int more(void)
{
	unsigned char c;

	return read(0, &c, 1) == 1 ? c : NONE;
}

static int key(int tenths)
{
	static int set;
	struct termios t;
	int c, n;

	if (pushed) {
		c = pushed;
		pushed = 0;
		return c;
	}
	if (set != tenths) {
		tcgetattr(0, &t);
		t.c_cc[VMIN] = 0;
		t.c_cc[VTIME] = set = tenths;
		tcsetattr(0, TCSANOW, &t);
	}
	c = more();
	if (c == 0x85)			/* F5 is as F4 */
		return F4;
	if (c >= 0x81 && c <= 0x84)	/* the keyboard of the PicoCalc: */
		return F1 + c - 0x81;
	if (c != 27)
		return c;
	c = more();
	switch (c) {			/* and its arrows, as a VT52 */
	case 'A': return UP;
	case 'B': return DOWN;
	case 'C': return RIGHT;
	case 'D': return LEFT;
	case 'H': return HOME;
	}
	if (c == 'O') {
		c = more();
		return c >= 'P' && c <= 'S' ? F1 + c - 'P' : NONE;
	}
	if (c != '[')
		return c == NONE ? 27 : NONE;
	c = more();
	if (c == '[') {			/* F1 to F5 of a Linux screen */
		c = more();
		return c == 'E' ? F4 : c >= 'A' && c <= 'D' ? F1 + c - 'A' : NONE;
	}
	for (n = 0; c >= '0' && c <= '9'; c = more())
		n = n * 10 + c - '0';
	switch (c) {
	case 'A': return UP;
	case 'B': return DOWN;
	case 'C': return RIGHT;
	case 'D': return LEFT;
	case 'H': return HOME;
	case '~':
		if (n == 1 || n == 7)
			return HOME;
		if (n == 5)
			return PGUP;
		if (n == 6)
			return PGDN;
		if (n == 15)
			return F4;
		if (n >= 11 && n <= 14)
			return F1 + n - 11;
	}
	return NONE;
}

static void on_signal(int s)
{
	stop = 1;
}

static void end(void)
{
	bg_end();
	in_use(NULL);
#ifdef SHOT				/* for tests: the last picture as a file */
	int f = creat("/tmp/shot", 0644);
	if (g_.pixels)
		write(f, g_.pixels, 320 * G_STRIDE);
	close(f);
#endif
	if (term)
		t_write("\033[0m\033[?25h\033[?1049l", 18);
	else
		g_close();
	tcsetattr(0, TCSANOW, &before);
}

/* The page after or before this one */
static void beside(int by)
{
	int i = find(page);

	if (nos && near[by > 0] > 0)
		go(near[by > 0], 0);
	else if (npages && i >= 0)
		go(pages[(i + by + npages) % npages].page, 0);
}

int main(int argc, char *argv[])
{
	struct termios t;
	time_t second = 0, now;
	int c, n, beats = 0, start = 0x100, terminal = 0;

	if (argc > 1 && !strcmp(argv[1], "-t")) {
		argc--;
		argv++;
		/* The PicoCalc itself has the picture, which is better */
		terminal = ioctl(1, PICOIOC_DRAW, NULL) == -1;
	}
	me = getpid();

	if (argc > 3 || (argc > 1 && argv[1][0] == '-') || (argc == 3 && (start = hex3(argv[2])) < 0) || (argc == 3 && strlen(argv[2]) != 3)) {
		fputs("usage: teletext [-t] [service or folder [page]]\nservices:\n", stderr);
		for (n = 0; n < SERVICES; n++)
			if (services[n].name)
				fprintf(stderr, "%s ", services[n].name);
		fputs("\n", stderr);
		return 1;
	}
	if (tcgetattr(0, &before)) {
		fputs("teletext: This needs a keyboard\n", stderr);
		return 1;
	}
	mkdir(CACHE, 0755);
	if (terminal) {
		if (t_open())
			return 1;
	} else if (g_open(320, 320)) {
		perror("teletext: the screen");
		return 1;
	}
	for (n = 0; n < 8 && !terminal; n++)
		g_palette(n, n & 1 ? 255 : 0, n & 2 ? 255 : 0, n & 4 ? 255 : 0);
	t = before;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_iflag &= ~ICRNL;
	tcsetattr(0, TCSANOW, &t);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);

	if (argc == 1)
		menu();
	else if (choose(argv[1])) {
	    if (pushed)
		menu();
	    else {
		end();
		fprintf(stderr, "teletext: %s\n", message);
		return 1;
	    }
	} else
		first_page(start);

	while (!stop) {
		c = key(2);
		now = time(NULL);
		if (c == 12)			/* Ctrl+L */
			term_all = 1;
		if (c == NONE) {
			if (collect() && numbers && !helping)
				show_numbers(nshown ? pages[shown[chosen]].page : page);
			if (now != second) {
				second = now;
				header(0);
			}
			if (++beats % 3 == 0) {		/* flashing: 0.6 s each */
				flash_off = !flash_off;
				for (n = 1; n < ROWS; n++)
					if (flashes[n]) {
						draw(1);
						break;
					}
			}
			icon();
			show();
			if (page && subs > 1 && !numbers && !helping && !hold && !reveal && now - turned >= seconds)
				turn(1);
			continue;
		}
		if (helping) {
			int only_back = c == 'h' || c == ' ' || c == 27 || c == 8 || c == 127 || c == '\r' || c == '\n';

			helping = 0;
			n = pending;
			if (!only_back && !numbers)
				pending = 0;	/* there is something else to do */
			if (listing)
				menu();
			else if (numbers)
				show_numbers(nshown ? pages[shown[chosen]].page : page);
			else
				back_to_page();
			if (only_back)
				continue;
			if (c == 'p' && !listing)
				pending = n;
		}
		if (c == 'h') {
			typed[0] = 0;
			help();
			continue;
		}
		if (listing) {
			if (c == UP)
				pick(-1);
			else if (c == DOWN)
				pick(1);
			else if (c == PGUP || c == LEFT)
				pick(-MENU_ROWS);
			else if (c == PGDN || c == RIGHT)
				pick(MENU_ROWS);
			else if (c == ' ')
				pick(picked / MENU_ROWS == (SERVICES - 1) / MENU_ROWS ? -SERVICES : MENU_ROWS);
			else if (c == HOME || c == '\t')
				pick(-SERVICES);
			else if ((c >= '1' && c <= '8') || c == '\r' || c == '\n') {
				if (choose(services[c < '1' ? picked : c - '0'].name) == 0)
					first_page(0x100);
				else
					menu();
			} else if (c == 'q' || c == 3)
				break;
			continue;
		}
		if (rubbed(c)) {
			header(0);
			show();
			continue;
		}
		if ((n = digit(c)) != 0) {
			if (n != 1)
				go(n, 0);
			else {
				header(0);
				show();
			}
			continue;
		}
		typed[0] = 0;
		if (numbers) {
			if (c == UP)
				choose_number(chosen - PER_ROW);
			else if (c == DOWN)
				choose_number(chosen + PER_ROW);
			else if (c == PGUP)
				choose_number(chosen < PER_PART ? 0 : chosen - PER_PART);
			else if (c == PGDN)
				choose_number(chosen + PER_PART < nshown ? chosen + PER_PART : nshown - 1);
			else if (c == LEFT)
				choose_number(chosen - 1);
			else if (c == RIGHT)
				choose_number(chosen + 1);
			else if (c == ' ')
				choose_number(numbers * PER_PART < nshown ? numbers * PER_PART : 0);
			else if ((c == '\r' || c == '\n') && nshown)
				go(pages[shown[chosen]].page, 0);
			else if (c == 'p' || c == 8 || c == 127 || c == 27)
				back_to_page();
			if (c != 'q' && c != 3 && c != 's' && c != '\t')
				continue;
		}
		switch (c) {
		case 'p': show_numbers(page); break;
		case 'q':
		case 3:
			stop = 1;
			break;
		case RIGHT: beside(1); break;
		case LEFT: beside(-1); break;
		case ' ':
		case PGDN:
		case DOWN: turn(1); break;
		case PGUP:
		case UP: turn(-1); break;
		case HOME:
		case '\t':
		case 'i':
			first_page(0x100);
			break;
		case F1: case F2: case F3: case F4:
			if (links[c - F1])
				go(links[c - F1], 0);
			break;
		case 8:
		case 127:
			if (nback)
				go(back[--nback], 1);
			break;
		case 'f':
			hold = !hold;
			time(&turned);
			status();
			break;
		case 'z':
			zoom = (zoom + 1) % 3;
			draw(0);
			break;
		case 'r':
			reveal = !reveal;
			draw(0);
			break;
		case 'u':
			go(page, 2);
			break;
		case 's':
			menu();
			break;
		default:
			header(0);
		}
	}
	end();
	return 0;
}
