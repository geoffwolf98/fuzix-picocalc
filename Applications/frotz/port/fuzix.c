/*
 * fuzix.c - Frotz on the screen and keyboard of the PicoCalc, or over ssh
 *
 * This file is part of the PicoCalc version of Frotz, and as Frotz is free software:
 * GNU General Public License, version 2 or (at your option) any later version.
 *
 * Every letter is one unit wide and high, and there are no colours or pictures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <termios.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include "frotz.h"

#define STORIES "/sd/Stories"

int story_fd = -1;
long story_start;

extern bool is_terminator(zchar);

static struct termios before;
static int on_screen, rows, cols, seed = -1, more = 1;
static int style, cur_y = 1, cur_x = 1;
static char save_dir[MAX_FILE_NAME + 1];

/* ---- Output ---- */

static char out[512];
static int out_n;

static void flush(void)
{
	int done = 0, n;

	while (done < out_n) {
		n = write(1, out + done, out_n - done);
		if (n <= 0 && errno != EINTR)
			break;
		if (n > 0)
			done += n;
	}
	out_n = 0;
}

static void put(int c)
{
	if (out_n == sizeof(out))
		flush();
	out[out_n++] = c;
}

static void puts_(const char *s)
{
	while (*s)
		put(*s++);
}

static void code(int a, int b, int c)
{
	char t[24];

	if (b)
		sprintf(t, "\033[%d;%d%c", a, b, c);
	else
		sprintf(t, "\033[%d%c", a, c);
	puts_(t);
}

/* One letter for each of Latin 1, as the PicoCalc has only ASCII */
static const char plain[] = " !cL*Y|S\"ca<--r-o+23'uP.,1o>123?AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";

static int letter(zchar c)
{
	if (c >= ZC_LATIN1_MIN)
		return plain[c - ZC_LATIN1_MIN];
	return c >= ' ' && c <= '~' ? c : '?';
}

static void show(int c)
{
	/* In the last column the cursor waits, and so the last line does not scroll */
	if (cur_x <= cols)
		put(c);
	cur_x++;
}

void os_display_char(zchar c)
{
	if (c == ZC_INDENT) {
		show(' '); show(' '); show(' ');
	} else if (c == ZC_GAP) {
		show(' '); show(' ');
	} else if (c >= ' ')
		show(letter(c));
}

void os_display_string(const zchar *s)
{
	zchar c;

	while ((c = *s++) != 0) {
		if (c == ZC_NEW_FONT || c == ZC_NEW_STYLE) {
			/* The style or font may be 0, which is not the end */
			if (c == ZC_NEW_STYLE)
				os_set_text_style(*s);
			s++;
		} else
			os_display_char(c);
	}
}

int os_char_width(zchar c)
{
	return c == ZC_INDENT ? 3 : c == ZC_GAP ? 2 : c >= ' ';
}

int os_string_width(const zchar *s)
{
	int w = 0;
	zchar c;

	while ((c = *s++) != 0) {
		if (c == ZC_NEW_FONT || c == ZC_NEW_STYLE)
			s++;
		else
			w += os_char_width(c);
	}
	return w;
}

void os_set_cursor(int y, int x)
{
	cur_y = y < 1 ? 1 : y > rows ? rows : y;
	cur_x = x < 1 ? 1 : x;
	code(cur_y, cur_x > cols ? cols : cur_x, 'H');
}

/* The PicoCalc itself shows no styles; over ssh they can be seen */
void os_set_text_style(int new)
{
	if (new == style)
		return;
	style = new;
	puts_("\033[0m");
	if (style & REVERSE_STYLE)
		puts_("\033[7m");
	if (style & BOLDFACE_STYLE)
		puts_("\033[1m");
	if (style & EMPHASIS_STYLE)
		puts_("\033[4m");
}

int os_get_text_style(void)
{
	return style;
}

void os_set_font(int font) {}
void os_set_colour(int fg, int bg) {}
int os_from_true_colour(zword c) { return DEFAULT_COLOUR; }
zword os_to_true_colour(int c) { return c == BLACK_COLOUR ? 0 : 0x7FFF; }
int os_peek_colour(void) { return BLACK_COLOUR; }

int os_font_data(int font, int *height, int *width)
{
	if (font != 0 && font != TEXT_FONT && font != FIXED_WIDTH_FONT)
		return 0;
	*height = *width = 1;
	return 1;
}

int os_check_unicode(int font, zchar c)
{
	return (c >= ' ' && c <= '~') || (c >= ZC_LATIN1_MIN && c <= ZC_LATIN1_MAX) ? 3 : 0;
}

/* Blank lines and a cursor that stands where it was */
void os_erase_area(int top, int left, int bottom, int right, int win)
{
	int y = cur_y, x = cur_x, s = style, i;

	os_set_text_style(0);
	if (top <= 1 && left <= 1 && bottom >= rows && right >= cols)
		puts_("\033[H\033[J");
	else for (; top <= bottom && top <= rows; top++) {
		code(top, left, 'H');
		if (right >= cols)
			puts_("\033[K");
		else
			for (i = left; i <= right; i++)
				put(' ');
	}
	os_set_text_style(s);
	os_set_cursor(y, x);
}

/* Whole lines only: but for version 6, windows are as wide as the screen */
void os_scroll_area(int top, int left, int bottom, int right, int n)
{
	int y = cur_y, x = cur_x, s = style, size, back = n < 0;

	if (bottom > rows)
		bottom = rows;
	size = bottom - top + 1;
	if (back)
		n = -n;
	if (n <= 0 || size <= 0)
		return;
	if (n >= size) {
		os_erase_area(top, left, bottom, right, 0);
		return;
	}
	os_set_text_style(0);
	if (top == 1 && bottom == rows && !back) {
		/* So that the PicoCalc and other screens can scroll back to it */
		code(rows, 1, 'H');
		while (n--)
			put('\n');
	} else {
		code(back ? bottom - n + 1 : top, 1, 'H');
		code(n, 0, 'M');
		code(back ? top : bottom - n + 1, 1, 'H');
		code(n, 0, 'L');
	}
	os_set_text_style(s);
	os_set_cursor(y, x);
}

bool os_repaint_window(int win, int y0, int y1, int x, int ys, int xs)
{
	return FALSE;
}

/* ---- Keyboard ---- */

static unsigned char keys[32];
static int keys_n;

/* The next byte. tenths: how long to wait for it, or -1. Then -1 if none came */
static int get_byte(int tenths)
{
	struct termios t;
	int n, c, now;

	flush();
	while (!keys_n) {
		if (tenths == 0)
			return -1;
		now = tenths < 0 || tenths > 250 ? 250 : tenths;
		tcgetattr(0, &t);
		t.c_cc[VMIN] = tenths < 0;
		t.c_cc[VTIME] = tenths < 0 ? 0 : now;
		tcsetattr(0, TCSANOW, &t);
		n = read(0, keys, sizeof(keys));
		if (n > 0)
			keys_n = n;
		else if (tenths < 0 && (n == 0 || errno != EINTR))
			os_quit(EXIT_FAILURE);	/* nobody there any more */
		else if (n == 0)
			tenths -= now;
	}
	c = keys[0];
	memmove(keys, keys + 1, --keys_n);
	return c;
}

static zchar get_key(int tenths)
{
	static const zchar arrow[] = {ZC_ARROW_UP, ZC_ARROW_DOWN, ZC_ARROW_RIGHT, ZC_ARROW_LEFT};
	static const char hot[] = "rpsunxdh";		/* in the order of ZC_HKEY_ */
	int c = get_byte(tenths), n;
	const char *p;

	switch (c) {
	case -1:
		return ZC_TIME_OUT;
	case '\n':
	case '\r':
		return ZC_RETURN;
	case 8:
	case 127:
		return ZC_BACKSPACE;
	case 21:			/* Ctrl-U */
		return ZC_DEL_TO_BOL;
	case 25:			/* Ctrl-Y */
		return ZC_HKEY_UNDO;
	case 16:			/* Ctrl-P and Ctrl-N, as in the shell */
		return ZC_ARROW_UP;
	case 14:
		return ZC_ARROW_DOWN;
	case 2:				/* Ctrl-B and Ctrl-F */
		return ZC_ARROW_LEFT;
	case 6:
		return ZC_ARROW_RIGHT;
	case 27:
		c = get_byte(2);
		if (c == -1)
			return ZC_ESCAPE;
		if (c == '[' || c == 'O') {
			for (n = 0; (c = get_byte(2)) != -1; n = n * 10 + c - '0')
				if (c < '0' || c > '9')
					break;
			if (c == 'P' && !n)
				return ZC_FKEY_F1;
			if (c == '~' && n >= 11 && n <= 15)
				return ZC_FKEY_F1 + n - 11;
		}
		if (c >= 'A' && c <= 'D')
			return arrow[c - 'A'];
		if (c >= 'P' && c <= 'T')
			return ZC_FKEY_F1 + c - 'P';
		p = c > 0 ? strchr(hot, c) : NULL;
		return p ? ZC_HKEY_MIN + (p - hot) : ZC_BAD;
	}
	return c >= ' ' && c < 127 ? c : ZC_BAD;
}

zchar os_read_key(int timeout, bool cursor)
{
	zchar c;

	do
		c = get_key(timeout ? timeout : -1);
	while (c == ZC_BAD || c == ZC_DEL_TO_BOL);
	return c;
}

void os_more_prompt(void)
{
	int x = cur_x, s = style;

	if (!more)
		return;
	os_set_text_style(0);
	puts_("[MORE]");
	os_read_key(0, TRUE);
	os_set_cursor(cur_y, x);
	puts_("      ");
	os_set_cursor(cur_y, x);
	os_set_text_style(s);
}

/* The lines before, each with a zero behind it, the newest first */
static char lines[512];

static const char *line_before(int n)
{
	const char *p = lines;

	while (n-- > 0 && *p)
		p += strlen(p) + 1;
	return p;
}

static void keep_line(const char *s)
{
	int n = strlen(s) + 1;

	if (n == 1 || n > 100 || !strcmp(lines, s))
		return;
	memmove(lines + n, lines, sizeof(lines) - n);
	memcpy(lines, s, n);
	lines[sizeof(lines) - 1] = lines[sizeof(lines) - 2] = 0;
}

static void redraw(int x, const zchar *buf, int from, int wipe)
{
	int i;

	os_set_cursor(cur_y, x + from);
	for (i = from; buf[i]; i++)
		show(letter(buf[i]));
	for (i = 0; i < wipe; i++)
		show(' ');
}

zchar os_read_line(int max, zchar *buf, int timeout, int width, int continued)
{
	static int at;
	int n = strlen((char *)buf), x = cur_x - n, old = -1, i, len;
	zchar c;

	if (max > width + n - 1)
		max = width + n - 1;
	if (!continued || at > n)
		at = n;
	for (;;) {
		os_set_cursor(cur_y, x + at);
		c = get_key(timeout ? timeout : -1);
		len = n;
		/* Keys the game asked for go first */
		if (c != ZC_BAD && c >= 0 && (c < ' ' || c > '~') && c != ZC_BACKSPACE && c != ZC_DEL_TO_BOL && is_terminator(c)) {
			os_set_cursor(cur_y, x + n);
			if (c == ZC_RETURN)
				keep_line((char *)buf);
			if (c != ZC_TIME_OUT)
				at = 0;
			return c;
		}
		switch (c) {
		case ZC_ARROW_LEFT:
			if (at)
				at--;
			break;
		case ZC_ARROW_RIGHT:
			if (at < n)
				at++;
			break;
		case ZC_BACKSPACE:
			if (!at)
				break;
			at--;
			memmove(buf + at, buf + at + 1, n-- - at);
			redraw(x, buf, at, 1);
			break;
		case ZC_ARROW_UP:
		case ZC_ARROW_DOWN:
			i = old + (c == ZC_ARROW_UP ? 1 : -1);
			if (i < -1 || (i >= 0 && !*line_before(i)))
				break;
			old = i;
			buf[0] = 0;
			if (i >= 0)
				strncat((char *)buf, line_before(i), max > 0 ? max : 0);
			/* fall through */
		case ZC_DEL_TO_BOL:
			if (c == ZC_DEL_TO_BOL)
				buf[0] = 0;
			at = n = strlen((char *)buf);
			redraw(x, buf, 0, len > n ? len - n : 0);
			break;
		default:
			if (c < ' ' || c > '~' || n >= max)
				break;
			memmove(buf + at + 1, buf + at, n++ - at + 1);
			buf[at] = c;
			redraw(x, buf, at++, 0);
		}
	}
}

/* ---- Files ---- */

/* Saved games are in a folder of their own: the card with the stories is read only */
char *os_read_file_name(const char *name, int flag)
{
	static char path[MAX_FILE_NAME * 2 + 8];
	static const char *const ext[] = {EXT_SAVE, EXT_SAVE, EXT_SCRIPT, EXT_COMMAND, EXT_COMMAND, EXT_AUX, EXT_AUX, EXT_AUX};
	zchar typed[60];
	const char *base = strrchr(name, '/');

	base = base ? base + 1 : name;
	if (f_setup.restore_mode) {
		/* A copy: z_restore frees the name before it uses the answer */
		sprintf(path, "%.*s", MAX_FILE_NAME, name);
		return path;
	}
	typed[0] = 0;
	if (flag != FILE_NO_PROMPT) {
		print_string("File name [");
		print_string(base);
		print_string("]: ");
		read_string(sizeof(typed) - 1, typed);
	}
	/* What a game asks for by itself is always in the folder */
	if (strchr((char *)typed, '/'))
		strcpy(path, (char *)typed);
	else {
		if (save_dir[0])
			mkdir(save_dir, 0700);
		sprintf(path, "%s%s%.*s", save_dir, save_dir[0] ? "/" : "", MAX_FILE_NAME, typed[0] ? (char *)typed : base);
	}
	base = strrchr(path, '/');
	if (!strchr(base ? base : path, '.'))
		strcat(path, ext[flag]);
	if (strlen(path) > MAX_FILE_NAME) {
		print_string("That name is too long.\n");
		return NULL;
	}
	if ((flag == FILE_SAVE || flag == FILE_SAVE_AUX || flag == FILE_RECORD || (flag == FILE_SCRIPT && typed[0]))
	    && access(path, 0) == 0 && !read_yes_or_no("There is one already. Replace it"))
		return NULL;
	return path;
}

static zlong four(const zbyte *p)
{
	return (zlong)p[0] << 24 | (zlong)p[1] << 16 | (zlong)p[2] << 8 | p[3];
}

/* A story, or a Blorb file with a story in it. Pictures and sounds in it are left out */
FILE *os_load_story(void)
{
	FILE *f = fopen(f_setup.story_file, "rb");
	zbyte b[12];
	long at;

	story_fd = open(f_setup.story_file, O_RDONLY);
	if (!f || story_fd == -1)
		return NULL;
	if (fread(b, 1, 12, f) == 12 && !memcmp(b, "FORM", 4) && !memcmp(b + 8, "IFRS", 4)) {
		for (at = 12; ; at += 8 + ((four(b + 4) + 1) & ~1UL)) {
			if (at < 0 || fseek(f, at, SEEK_SET) || fread(b, 1, 8, f) != 8 || four(b + 4) > 0x7FFFFF0)
				os_fatal("No Z-machine story in this file");
			if (!memcmp(b, "ZCOD", 4))
				break;
		}
		story_start = at + 8;
	}
	fseek(f, story_start, SEEK_SET);
	return f;
}

int os_storyfile_seek(FILE *f, long offset, int whence)
{
	return fseek(f, whence == SEEK_SET ? offset + story_start : offset, whence);
}

int os_storyfile_tell(FILE *f)
{
	return ftell(f) - story_start;
}

/* ---- Start and end ---- */

static void leave(void)
{
	if (!on_screen)
		return;
	on_screen = 0;
	style = -1;
	os_set_text_style(0);
	code(rows, 1, 'H');
	put('\n');
	flush();
	tcsetattr(0, TCSADRAIN, &before);
}

static void on_signal(int n)
{
	leave();
	_exit(128 + n);
}

void os_quit(int status)
{
	leave();
	exit(status);
}

void os_fatal(const char *s, ...)
{
	va_list a;

	leave();
	fputs("frotz: ", stderr);
	va_start(a, s);
	vfprintf(stderr, s, a);
	va_end(a);
	fputc('\n', stderr);
	exit(EXIT_FAILURE);
}

void os_warn(const char *s, ...)
{
	char t[160];
	va_list a;

	va_start(a, s);
	vsnprintf(t, sizeof(t), s, a);
	va_end(a);
	print_string("\nWarning: ");
	print_string(t);
	print_string("\n");
}

void os_init_setup(void)
{
	f_setup.undo_slots = 20;
}

static void usage(void)
{
	DIR *d;
	struct dirent *e;
	const char *p;
	int n = 0;

	puts("usage: frotz [-m] [-x] [-s number] [-u number] [-L saved] story\n"
		"  -m  no [MORE]\n"
		"  -x  g, x and z are again, examine and wait\n"
		"  -s  the same random numbers each time\n"
		"  -u  how many turns can be undone (20)\n"
		"  -L  go on with a saved game");
	d = opendir(STORIES);
	if (!d) {
		puts("Put stories (.z3, .z5, .z8 ...) in a folder Stories on the SD card");
		return;
	}
	puts("Stories in " STORIES ":");
	while ((e = readdir(d)) != NULL) {
		p = strrchr(e->d_name, '.');
		if (!p || (p[1] != 'z' && p[1] != 'Z'))
			continue;
		n += strlen(e->d_name) + 2;
		if (n > 60) {
			putchar('\n');
			n = strlen(e->d_name) + 2;
		}
		printf("%s  ", e->d_name);
	}
	putchar('\n');
	closedir(d);
}

/* As typed, or in the folder with stories, with or without the end of the name */
static char *find_story(const char *name)
{
	static char path[MAX_FILE_NAME + 1];
	DIR *d;
	struct dirent *e;
	int n = strlen(name);

	if (access(name, 0) == 0 || strchr(name, '/') || n > MAX_FILE_NAME - 50)
		return (char *)name;
	sprintf(path, STORIES "/%s", name);
	if (access(path, 0) == 0)
		return path;
	d = opendir(STORIES);
	while (d && (e = readdir(d)) != NULL)
		if (!strncasecmp(e->d_name, name, n) && e->d_name[n] == '.' && (e->d_name[n + 1] | 32) == 'z') {
			sprintf(path, STORIES "/%s", e->d_name);
			closedir(d);
			return path;
		}
	if (d)
		closedir(d);
	return (char *)name;
}

static char *with(const char *a, int n, const char *b)
{
	char *s = malloc(n + strlen(b) + 1);

	if (!s)
		os_fatal("Out of memory");
	memcpy(s, a, n);
	strcpy(s + n, b);
	return s;
}

void os_process_arguments(int argc, char *argv[])
{
	const char *p, *home = getenv("HOME");
	int c, n;

	while ((c = zgetopt(argc, argv, "mxs:u:L:h")) != EOF)
		switch (c) {
		case 'm': more = 0; break;
		case 'x': f_setup.expand_abbreviations = 1; break;
		case 's': seed = atoi(zoptarg) & 0x7FFF; break;
		case 'u':
			f_setup.undo_slots = atoi(zoptarg);
			if (f_setup.undo_slots < 0 || f_setup.undo_slots > 100)
				os_fatal("-u is from 0 to 100");
			break;
		case 'L':
			f_setup.restore_mode = 1;
			f_setup.tmp_save_name = zoptarg;
			break;
		default:
			usage();
			exit(c != 'h');
		}
	if (zoptind != argc - 1) {
		usage();
		exit(zoptind != argc);
	}
	if (home && strlen(home) < 30)
		sprintf(save_dir, "%s/frotz", strcmp(home, "/") ? home : "");
	f_setup.story_file = find_story(argv[zoptind]);
	p = strrchr(f_setup.story_file, '/');
	p = p ? p + 1 : f_setup.story_file;
	n = strchr(p, '.') ? strrchr(p, '.') - p : strlen(p);
	if (n > 24)
		n = 24;		/* a name on the disk has at most 30 */
	f_setup.story_name = with(p, n, "");
	f_setup.script_name = with(p, n, EXT_SCRIPT);
	f_setup.command_name = with(p, n, EXT_COMMAND);
	f_setup.aux_name = with(p, n, EXT_AUX);
	if (!f_setup.restore_mode)
		f_setup.save_name = with(p, n, EXT_SAVE);
	else if (access(f_setup.tmp_save_name, 0) && !strchr(f_setup.tmp_save_name, '/')) {
		p = with(save_dir, strlen(save_dir), "/");
		p = with(p, strlen(p), f_setup.tmp_save_name);
		f_setup.save_name = with(p, strlen(p), strchr(f_setup.tmp_save_name, '.') ? "" : EXT_SAVE);
	} else
		f_setup.save_name = with(f_setup.tmp_save_name, strlen(f_setup.tmp_save_name), "");
}

void os_init_screen(void)
{
	struct termios t;
	struct winsize w;

	if (tcgetattr(0, &before) == -1)
		os_fatal("This needs a keyboard and a screen");
	if (ioctl(1, TIOCGWINSZ, &w) == -1 || !w.ws_row || !w.ws_col)
		w.ws_row = 24, w.ws_col = 80;
	rows = w.ws_row;
	cols = w.ws_col > 250 ? 250 : w.ws_col;
	if (rows > 250)
		rows = 250;
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	signal(SIGQUIT, on_signal);
	signal(SIGTSTP, SIG_IGN);
	t = before;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_iflag &= ~(ICRNL | IXON);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(0, TCSADRAIN, &t);
	on_screen = 1;

	z_header.screen_rows = z_header.screen_height = rows;
	z_header.screen_cols = z_header.screen_width = cols;
	z_header.font_width = z_header.font_height = 1;
	z_header.default_foreground = WHITE_COLOUR;
	z_header.default_background = BLACK_COLOUR;
	z_header.interpreter_number = z_header.version == V6 ? INTERP_MSDOS : INTERP_DEC_20;
	z_header.interpreter_version = 'F';
	if (z_header.version == V3)
		z_header.config |= CONFIG_SPLITSCREEN;
	if (z_header.version >= V4)
		/* The PicoCalc shows no italics: games then use capitals */
		z_header.config = (z_header.config & ~(CONFIG_BOLDFACE | CONFIG_EMPHASIS)) | CONFIG_FIXED | CONFIG_TIMEDINPUT;
	if (z_header.version >= V5) {
		z_header.config &= ~(CONFIG_COLOUR | CONFIG_PICTURES | CONFIG_SOUND);
		z_header.flags &= ~(GRAPHICS_FLAG | MOUSE_FLAG | COLOUR_FLAG | SOUND_FLAG | MENU_FLAG);
		if (!f_setup.undo_slots)
			z_header.flags &= ~UNDO_FLAG;
	}
	puts_("\033[H\033[J");
}

void os_reset_screen(void)
{
	int s = style;

	os_set_text_style(0);
	print_string("[Press any key to leave.]");
	flush_buffer();
	os_read_key(0, TRUE);
	style = s;
}

int os_random_seed(void)
{
	return seed >= 0 ? seed : (time(NULL) ^ getpid()) & 0x7FFF;
}

void os_restart_game(int stage) {}
void os_tick(void) {}

/* ---- Beeps, and what the PicoCalc does not have ---- */

void os_beep(int number)
{
	put(7);
}

void os_init_sound(void) {}
void os_prepare_sample(int number) {}
void os_start_sample(int number, int volume, int repeats, zword eos) {}
void os_stop_sample(int number) {}
void os_finish_with_sample(int number) {}
void os_draw_picture(int number, int y, int x) {}

bool os_picture_data(int number, int *height, int *width)
{
	*height = *width = 0;
	return FALSE;
}
