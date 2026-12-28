/*
 * less: look through files and what other programs print
 *
 * Written for the PicoCalc, with the keys of the well known less. Nothing is
 * kept in memory but a few blocks: a place in the text is its offset in the
 * file. What comes down a pipe is copied to a file in /tmp as it is needed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <regexp.h>

#define MAXROWS	100
#define MAXCOLS	250		/* as vi */
#define BLOCK	512
#define BLOCKS	4
#define LONGEST	2000		/* go back at most this far for a line's start,
				   and search this much of a line at a time */

static int rows = 24, cols = 80;	/* the text: the status line is below */
static int tty = -1;
static struct termios oldterm;
static int termset;
static volatile int stopped;		/* Ctrl-C */
static volatile char resized;

static char **files;			/* the names on the command line */
static int nfiles, filen;
static const char *name;
static int fd = -1;
static int feed = -1;			/* the pipe, until it ends */
static off_t size;			/* of the file, or of the pipe so far */

static off_t at[MAXROWS+1];		/* where each row starts, and the next */
static int shift;			/* columns moved to the right, with -S */
static int chop, numbers, nocase, quitend, onescreen;
static const char *message;

static char pattern[80];
static int backwards;
static regexp *prog;
static off_t marks[27];			/* a to z, and ' */

/* ---- The terminal ---- */

static char out[256];
static int nout;

static void flush(void)
{
	char *p = out;
	int n;

	while (nout > 0) {
		n = write(1, p, nout);
		if (n <= 0 && errno != EINTR)
			break;
		if (n > 0) {
			p += n;
			nout -= n;
		}
	}
	nout = 0;
}

static void putch(char c)
{
	if (nout == sizeof(out))
		flush();
	out[nout++] = c;
}

static void put(const char *s)
{
	while (*s)
		putch(*s++);
}

static void go(int row)
{
	char b[16];

	sprintf(b, "\033[%d;1H", row + 1);
	put(b);
}

/* The window. The last row is for the status */
static void getsize(void)
{
	struct winsize ws;

	if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 1 && ws.ws_col > 0) {
		rows = ws.ws_row;
		cols = ws.ws_col;
	}
	if (rows > MAXROWS)
		rows = MAXROWS;
	if (rows < 3)
		rows = 3;
	if (cols > MAXCOLS)
		cols = MAXCOLS;
	if (cols < 20)
		cols = 20;
	rows--;
}

static void onresize(int sig)
{
	resized = 1;
	signal(SIGWINCH, onresize);
}

static void restore(void)
{
	if (termset)
		tcsetattr(tty, TCSANOW, &oldterm);
	termset = 0;
}

static void quit(int code)
{
	if (termset) {
		go(rows);
		put("\033[K");
		flush();
	}
	restore();
	exit(code);
}

static void onsignal(int sig)
{
	if (sig != SIGINT)
		quit(1);
	stopped = 1;
	signal(SIGINT, onsignal);
}

static void setterm(void)
{
	struct termios t;

	if (tcgetattr(tty, &oldterm) < 0)
		return;
	t = oldterm;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_iflag &= ~(ICRNL | INLCR);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(tty, TCSANOW, &t);
	termset = 1;
}

/* a key, or -1 if none comes within a tenth of a second */
static int soon(void)
{
	struct termios t;
	unsigned char c;
	int n;

	tcgetattr(tty, &t);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 1;
	tcsetattr(tty, TCSANOW, &t);
	n = read(tty, &c, 1);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(tty, TCSANOW, &t);
	return n == 1 ? c : -1;
}

#define UP	256
#define DOWN	257
#define RIGHT	258
#define LEFT	259
#define HOME	260
#define END	261
#define DELETE	262
#define PAGEUP	263
#define PAGEDOWN 264
#define NOKEY	265
#define RESIZED	266

static int key(void)
{
	unsigned char c;
	int n;

	flush();
	do {
		if (resized) {
			resized = 0;
			return RESIZED;
		}
		n = read(tty, &c, 1);
		if (n < 0 && errno == EINTR) {
			if (stopped)
				return 3;
			continue;
		}
		if (n <= 0)
			quit(1);
	} while (n != 1);
	if (c != 27)
		return c;
	n = soon();
	if (n == '[' || n == 'O')
		n = soon();
	switch (n) {
	case -1: return 27;
	case 'A': return UP;
	case 'B': return DOWN;
	case 'C': return RIGHT;
	case 'D': return LEFT;
	case 'H': return HOME;
	case 'F':
	case 'N': return END;
	case 'M': return DELETE;
	case '5': soon(); return PAGEUP;
	case '6': soon(); return PAGEDOWN;
	}
	return NOKEY;
}

/* ---- The file ---- */

static struct block {
	off_t start;			/* -1: empty */
	int len;
	unsigned used;
	unsigned char data[BLOCK];
} cache[BLOCKS];

static void emptycache(void)
{
	int i;

	for (i = 0; i < BLOCKS; i++)
		cache[i].start = -1;
}

/* Copy some more of the pipe to the file. Returns 0 at its end. */
static int more(void)
{
	char b[BLOCK];
	int n;

	if (feed < 0)
		return 0;
	do
		n = read(feed, b, sizeof(b));
	while (n < 0 && errno == EINTR && !stopped);
	if (n < 0 && errno == EINTR)
		return 0;
	if (n > 0) {
		lseek(fd, size, SEEK_SET);
		if (write(fd, b, n) == n) {
			int i;
			/* the last block was cached before it was full */
			for (i = 0; i < BLOCKS; i++)
				if (cache[i].start >= 0 && cache[i].start + BLOCK > size)
					cache[i].start = -1;
			size += n;
			return 1;
		}
		message = "/tmp is full: this is not all of it";
	}
	close(feed);
	feed = -1;
	return 0;
}

/* The character at this offset, or -1 after the end */
static int byte(off_t o)
{
	static struct block *last = cache;
	static unsigned uses;
	struct block *b, *old;
	off_t start;

	if (o < 0)
		return -1;
	if (last->start >= 0 && o >= last->start && o < last->start + last->len)
		return last->data[o - last->start];
	while (o >= size)
		if (!more())
			return -1;
	start = o & ~(off_t)(BLOCK - 1);
	old = cache;
	for (b = cache; b < cache + BLOCKS; b++) {
		if (b->start == start && o < start + b->len)
			break;
		if (b->start < 0 || (old->start >= 0 && b->used < old->used))
			old = b;
	}
	if (b == cache + BLOCKS) {
		b = old;
		b->start = -1;
		if (lseek(fd, start, SEEK_SET) < 0)
			return -1;
		b->len = read(fd, b->data, BLOCK);
		if (b->len <= o - start) {	/* it got shorter, or an error */
			size = o;
			return -1;
		}
		b->start = start;
	}
	b->used = ++uses;
	last = b;
	return b->data[o - start];
}

/* Where the line with this offset in it starts */
static off_t linestart(off_t o)
{
	off_t stop = o > LONGEST ? o - LONGEST : 0;

	while (o > stop && byte(o - 1) != '\n')
		o--;
	return o;
}

/* The start of the next line, or the end */
static off_t nextline(off_t o)
{
	int c;

	while ((c = byte(o)) >= 0) {
		o++;
		if (c == '\n' || stopped)
			break;
	}
	return o;
}

/* The number of the line at this offset. The last answer is kept, and only
   the text between there and here is looked at. */
static off_t knownat;
static long knownline = 1;

static long lineat(off_t o)
{
	while (knownat < o && !stopped)
		if (byte(knownat++) == '\n')
			knownline++;
	while (knownat > o && !stopped)
		if (byte(--knownat) == '\n')
			knownline--;
	return knownline;
}

/* ---- Rows of text ---- */

static int margin(void)
{
	return numbers ? 6 : 0;
}

/* Lay out the row that starts here, and return where the next one does. The
   text goes in buf if there is one. x_x, _x and x-over-x, which is how manual
   pages ask for bold and underlined, come out as x. */
static off_t row(off_t o, char *buf)
{
	int width = cols - margin();
	int col = -shift, n, i, c;
	char t[8];

	while ((c = byte(o)) >= 0) {
		if (c == '\n') {
			o++;
			break;
		}
		if (c == '\r' && byte(o + 1) == '\n') {
			o++;
			continue;
		}
		if (c == '\b' && col > -shift) {
			o++;
			col--;
			c = byte(o);
			if (c < ' ')
				continue;
			if (c == '_' && buf && col >= 0 && col < width && buf[col] != ' ') {
				o++;
				col++;
				continue;
			}
		}
		n = 1;
		t[0] = c;
		if (c == '\t') {
			n = 8 - ((col + shift) & 7);
			memset(t, ' ', n);
		} else if (c < ' ' || c == 127) {
			n = 2;
			t[0] = '^';
			t[1] = c ^ 64;
		}
		if (chop) {
			if (col >= width) {
				o = nextline(o);
				break;
			}
		} else if (col + n > width && (c != '\t' || col >= width))
			break;		/* a tab may go over the edge */
		if (buf)
			for (i = 0; i < n; i++)
				if (col + i >= 0 && col + i < width)
					buf[col + i] = t[i];
		col += n;
		o++;
	}
	return o;
}

/* The row before the one at this offset */
static off_t before(off_t o)
{
	off_t p, next;

	if (o <= 0)
		return 0;
	p = linestart(o - 1);
	if (chop)
		return p;
	while ((next = row(p, NULL)) < o && next > p)
		p = next;
	return p;
}

static void drawrow(off_t o)
{
	char buf[MAXCOLS + 1], num[12];
	int n;

	if (byte(o) < 0) {
		put("~\033[K");
		return;
	}
	n = cols - margin();
	memset(buf, ' ', n);
	row(o, buf);
	while (n > 0 && buf[n - 1] == ' ')
		n--;
	buf[n] = 0;
	if (numbers) {
		if (o == 0 || byte(o - 1) == '\n')
			sprintf(num, "%5ld ", lineat(o));
		else
			strcpy(num, "      ");
		num[6] = 0;		/* 100000 lines: no room for the space */
		put(num);
	}
	put(buf);
	if (n + margin() < cols)
		put("\033[K");
}

/* Fill in the offsets from the top row down, and draw it all */
static void draw(off_t top)
{
	int i;

	at[0] = top;
	put("\033[H");
	for (i = 0; i < rows; i++) {
		at[i + 1] = row(at[i], NULL);
		drawrow(at[i]);
		put("\r\n");
	}
}

/* ---- Moving ---- */

static int atend(void)
{
	return byte(at[rows]) < 0;
}

static void down(int n)
{
	int i;

	if (n <= 0)
		return;
	if (n >= rows) {		/* it's all new */
		off_t top = at[0], next = at[rows];

		while (n > 0 && byte(next) >= 0 && !stopped) {
			top = row(top, NULL);
			next = row(next, NULL);
			n--;
		}
		draw(top);
		return;
	}
	go(rows);
	for (; n > 0 && !atend() && !stopped; n--) {
		drawrow(at[rows]);
		put("\r\n");
		for (i = 0; i < rows; i++)
			at[i] = at[i + 1];
		at[rows] = row(at[rows], NULL);
	}
}

static void up(int n)
{
	off_t top = at[0];
	int i, k;

	for (k = 0; k < n && top > 0 && !stopped; k++)
		top = before(top);
	if (k == 0)
		return;
	if (k >= rows) {
		draw(top);
		return;
	}
	for (i = rows; i >= k; i--)
		at[i] = at[i - k];
	put("\033[H");
	for (i = 0; i < k; i++)
		put("\033[L");
	for (i = 0; i < k; i++) {
		at[i] = top;
		drawrow(top);
		put("\r\n");
		top = row(top, NULL);
	}
}

static void jump(off_t top)
{
	if (top != at[0]) {
		marks[26] = at[0];
		draw(top);
	}
}

static void toend(void)
{
	off_t o;
	int i;

	while (feed >= 0 && more() && !stopped)
		;
	o = size;
	for (i = 0; i < rows && o > 0; i++)
		o = before(o);
	jump(o);
}

static void toline(long n)
{
	off_t o = knownat;

	/* back to it from the last known place, or on */
	if (n < knownline)
		while (knownline > n - 1 && knownat > 0 && !stopped)
			lineat(linestart(knownat - 1));
	o = linestart(knownat);
	while (lineat(o) < n && byte(o) >= 0 && !stopped)
		o = nextline(o);
	if (byte(o) < 0)
		message = "There are not that many lines";
	else
		jump(o);
}

static void topercent(long n)
{
	while (feed >= 0 && more() && !stopped)
		;
	if (n >= 100)
		toend();
	else
		jump(linestart(size / 100 * n + size % 100 * n / 100));
}

/* ---- Searching ---- */

void regerror(const char *why)
{
	message = why;
}

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int setpattern(char *s)
{
	char p[sizeof(pattern)];
	int i;

	if (*s)
		strcpy(pattern, s);
	if (!*pattern) {
		message = "Nothing to search for yet";
		return 0;
	}
	for (i = 0; (p[i] = pattern[i]) != 0; i++)
		if (nocase)
			p[i] = lower(p[i]);
	free(prog);
	message = "Bad pattern";
	prog = regcomp(p);
	if (!prog)
		return 0;
	message = NULL;
	return 1;
}

/* Is the pattern in the line that starts here? */
static int inline_(off_t o)
{
	static char b[LONGEST + 1];
	int c, n;

	do {
		n = 0;
		while ((c = byte(o)) >= 0 && c != '\n' && n < LONGEST) {
			o++;
			if (c == '\b') {
				if (n)
					n--;
				/* x over _ or _ over x: keep the x */
				if (byte(o) == '_') {
					n++;
					o++;
				}
			} else if (c && c != '\r')
				b[n++] = nocase ? lower(c) : c;
		}
		b[n] = 0;
		if (regexec(prog, b))
			return 1;
	} while (c >= 0 && c != '\n');
	return 0;
}

static void search(int back, int count)
{
	off_t o = linestart(at[0]), p;

	if (!prog && !setpattern(""))
		return;
	while (count > 0) {
		if (back) {
			if (o == 0)
				break;
			o = linestart(o - 1);
		} else {
			p = nextline(o);
			if (byte(p) < 0)
				break;
			o = p;
		}
		if (stopped)
			return;
		if (inline_(o))
			count--;
	}
	if (count > 0)
		message = "Not found";
	else
		jump(o);
}

/* ---- The status line ---- */

static void status(void)
{
	char b[MAXCOLS + 80];
	const char *n;
	long line;

	go(rows);
	if (message)
		strncpy(b, message, sizeof(b) - 1), b[sizeof(b) - 1] = 0;
	else {
		n = name;
		if ((int)strlen(n) > cols / 3)
			n += strlen(n) - cols / 3;
		line = lineat(at[0]);
		sprintf(b, "%s  line %ld", n, line);
		if (nfiles > 1)
			sprintf(b + strlen(b), "  file %d of %d", filen + 1, nfiles);
		if (atend())
			strcat(b, filen + 1 < nfiles ? "  (END, :n for the next)" : "  (END, q to quit)");
		else if (feed < 0)
			sprintf(b + strlen(b), "  %d%%", (int)(at[rows] / (size / 100 + 1)));
	}
	b[cols - 1] = 0;
	put("\033[7m");
	put(b);
	put("\033[m\033[K");
	message = NULL;
}

/* Read a line at the bottom of the screen. Returns 0 if they gave up. */
static int ask(const char *prompt, char *s, int max)
{
	int n = 0, c;

	if (max > cols - 2)
		max = cols - 2;
	go(rows);
	put(prompt);
	put("\033[K");
	for (;;) {
		c = key();
		if (c == '\r' || c == '\n') {
			s[n] = 0;
			return 1;
		}
		if (c == '\b' || c == 127) {
			if (n == 0)
				return 0;
			n--;
			put("\b \b");
		} else if (c == 21) {
			while (n > 0) {
				n--;
				put("\b \b");
			}
		} else if (c == 27 || c == 3)
			return 0;
		else if (c >= ' ' && c < 127 && n < max - 1) {
			s[n++] = c;
			putch(c);
		}
	}
}

static const char *const help[] = {
	"space f    next page",
	"b          previous page",
	"d u        half a page down, up",
	"Enter j    a line down (or cursor key)",
	"k          a line up (or cursor key)",
	"g G        the start, the end",
	"50g 50%    line 50, half way",
	"/word      search on",
	"?word      search back",
	"n N        same again, other way",
	"ma 'a      mark a place, go back to it",
	"''         where I was before",
	"-N -S -i   line numbers, cut long lines,",
	"           ignore capitals: on or off",
	"left right move sideways, with -S",
	":n :p      next file, previous file",
	"=          about this file",
	"q          quit",
	NULL
};

static void showhelp(void)
{
	const char *const *h = help;
	int i, c = 0;

	while (*h && c != 'q') {
		put("\033[H");
		for (i = 0; i < rows; i++) {
			if (*h)
				put(*h++);
			put("\033[K\r\n");
		}
		put("Press a key\033[K");
		c = key();
	}
	draw(at[0]);
}

/* ---- Files ---- */

static int openfile(int n)
{
	struct stat st;
	int f, i;

	if (n < nfiles) {
		f = open(files[n], O_RDONLY);
		if (f < 0 || fstat(f, &st) < 0) {
			if (f >= 0)
				close(f);
			message = "Can't open that file";
			return 0;
		}
		if (S_ISDIR(st.st_mode)) {
			close(f);
			message = "That is a directory";
			return 0;
		}
		if (fd >= 0)
			close(fd);
		fd = f;
		size = st.st_size;
		name = files[n];
		filen = n;
		if (!S_ISREG(st.st_mode) && st.st_size == 0)
			size = 0;
	}
	emptycache();
	knownat = 0;
	knownline = 1;
	shift = 0;
	for (i = 0; i < 27; i++)
		marks[i] = 0;
	at[0] = 0;
	return 1;
}

static void copyout(void)
{
	off_t o;
	int c;

	for (o = 0; (c = byte(o)) >= 0; o++)
		putch(c);
	flush();
}

static void option(char c)
{
	switch (c) {
	case 'N': numbers = !numbers; break;
	case 'S': chop = !chop; shift = 0; break;
	case 'i':
	case 'I': nocase = !nocase; break;
	case 'e':
	case 'E': quitend = !quitend; break;
	case 'F': onescreen = !onescreen; break;
	default: message = "The options are -N -S -i -e -F"; break;
	}
}

static void usage(void)
{
	static const char u[] = "usage: less [-NSieF] [+line | +G | +/word] [file ...]\n";

	write(2, u, sizeof(u) - 1);
	exit(1);
}

int main(int argc, char *argv[])
{
	char line[80], *start = NULL, *p;
	char temp[] = "/tmp/lessXXXXXX";
	long n;
	int c, i, bad;

	while (argc > 1 && ((argv[1][0] == '-' && argv[1][1]) || argv[1][0] == '+')) {
		if (argv[1][0] == '+')
			start = argv[1] + 1;
		else if (strcmp(argv[1], "--") == 0) {
			argc--;
			argv++;
			break;
		} else
			for (p = argv[1] + 1; *p; p++) {
				option(*p);
				if (message)
					usage();
			}
		argc--;
		argv++;
	}
	files = argv + 1;
	nfiles = argc - 1;
	if (nfiles == 1 && strcmp(files[0], "-") == 0)
		nfiles = 0;
	if (nfiles == 0) {
		if (isatty(0))
			usage();
		name = "(input)";
		fd = mkstemp(temp);
		if (fd < 0) {
			perror("less: /tmp");
			exit(1);
		}
		unlink(temp);
		feed = 0;
		openfile(0);
	} else {
		for (i = 0; i < nfiles && !openfile(i); i++) {
			write(2, files[i], strlen(files[i]));
			write(2, ": ", 2);
			write(2, message, strlen(message));
			write(2, "\n", 1);
			message = NULL;
		}
		if (i == nfiles)
			exit(1);
	}

	if (!isatty(1)) {		/* less file | something */
		copyout();
		for (i = filen + 1; i < nfiles; i++)
			if (openfile(i))
				copyout();
		exit(0);
	}
	tty = open("/dev/tty", O_RDONLY);
	if (tty < 0)
		tty = 2;
	getsize();

	if (onescreen) {
		off_t o = 0;

		for (i = 0; i < rows && byte(o) >= 0; i++)
			o = row(o, NULL);
		if (byte(o) < 0) {
			copyout();
			exit(0);
		}
	}
	signal(SIGINT, onsignal);
	signal(SIGTERM, onsignal);
	signal(SIGHUP, onsignal);
	signal(SIGWINCH, onresize);
	setterm();
	draw(0);
	if (start) {
		if (*start == '/') {
			if (strlen(start) < sizeof(pattern) && setpattern(start + 1)) {
				if (inline_(0))
					;	/* it's there already */
				else
					search(0, 1);
			}
		} else if (*start == 'G' || !*start)
			toend();
		else
			toline(atol(start));
	}

	for (;;) {
		if (stopped) {
			stopped = 0;
			draw(at[0]);
			message = "Stopped";
		}
		status();
		c = key();
		if (c == RESIZED) {
			off_t o = at[0];

			getsize();
			put("\033[H\033[J");
			/* In a long line, rows begin elsewhere now */
			if (o > 0 && byte(o - 1) != '\n')
				o = before(o);
			draw(o);
			continue;
		}
		n = 0;
		if (c >= '0' && c <= '9') {
			go(rows);
			putch(':');
			put("\033[K");
			while (c >= '0' && c <= '9') {
				if (n < 100000000L) {
					n = n * 10 + c - '0';
					putch(c);
				}
				c = key();
			}
		}
		i = n > 0 && n < 10000 ? n : n ? 10000 : 1;
		stopped = 0;
		bad = 0;
		/* the status line has to go before anything scrolls */
		go(rows);
		put("\033[K");
		switch (c) {
		case 'q':
		case 'Q':
			quit(0);
		case 'Z':
			if (key() == 'Z')
				quit(0);
			break;
		case ' ':
		case 'f':
		case 6:
		case 22:
		case 'z':
		case PAGEDOWN:
			if (atend() && quitend)
				quit(0);
			down(n ? i : rows);
			break;
		case 'b':
		case 2:
		case 'w':
		case PAGEUP:
			up(n ? i : rows);
			break;
		case 'd':
		case 4:
			down(n ? i : rows / 2);
			break;
		case 'u':
		case 21:
			up(n ? i : rows / 2);
			break;
		case '\r':
		case '\n':
		case 'j':
		case 'e':
		case 5:
		case 14:
		case DOWN:
			if (atend() && quitend)
				quit(0);
			down(i);
			break;
		case 'k':
		case 'y':
		case 25:
		case 16:
		case UP:
			up(i);
			break;
		case 'g':
		case '<':
		case HOME:
			if (n > 1)
				toline(n);
			else
				jump(0);
			break;
		case 'G':
		case '>':
		case END:
			if (n)
				toline(n);
			else
				toend();
			break;
		case 'p':
		case '%':
			topercent(n);
			break;
		case LEFT:
		case RIGHT:
			if (!chop) {
				message = "Long lines are wrapped: type -S to cut them";
				break;
			}
			shift += c == RIGHT ? cols / 2 : -(cols / 2);
			if (shift < 0)
				shift = 0;
			draw(at[0]);
			break;
		case '/':
		case '?':
			line[0] = c;
			line[1] = 0;
			i = c == '?';
			if (ask(line, line, sizeof(line)) && setpattern(line)) {
				backwards = i;
				search(i, 1);
			}
			break;
		case 'n':
			search(backwards, i);
			break;
		case 'N':
			search(!backwards, i);
			break;
		case 'm':
			c = key();
			if (c >= 'a' && c <= 'z')
				marks[c - 'a'] = at[0];
			else
				bad = 1;
			break;
		case '\'':
			c = key();
			if (c >= 'a' && c <= 'z')
				jump(marks[c - 'a']);
			else if (c == '\'')
				jump(marks[26]);
			else
				bad = 1;
			break;
		case '-':
			put("-");
			c = key();
			if (c == 27 || c == 3)
				break;
			option(c);
			if (*pattern && (c == 'i' || c == 'I'))
				setpattern("");
			if (!message || c == 'i' || c == 'I')
				draw(linestart(at[0]));
			break;
		case ':':
			put(":");
			c = key();
			if (c == 'q' || c == 'Q')
				quit(0);
			if (c == 'n' || c == 'p') {
				i = filen + (c == 'n' ? 1 : -1);
				if (nfiles == 0 || i < 0 || i >= nfiles)
					message = c == 'n' ? "This is the last file" : "This is the first file";
				else if (openfile(i))
					draw(0);
			} else
				bad = 1;
			break;
		case '=':
		case 7:
			i = 0;
			sprintf(line, "%.30s: line %ld, byte %ld of %ld%s", name,
				lineat(at[0]), (long)at[0], (long)size,
				feed >= 0 ? " so far" : "");
			message = line;
			break;
		case 'h':
		case 'H':
			showhelp();
			break;
		case 'r':
		case 'R':
		case 12:
			emptycache();
			if (nfiles) {
				struct stat st;
				if (fstat(fd, &st) == 0)
					size = st.st_size;
			}
			draw(at[0]);
			break;
		case 3:
		case 27:
		case NOKEY:
			break;
		default:
			bad = 1;
			break;
		}
		if (bad)
			message = "Type h for help, q to quit";
	}
}
