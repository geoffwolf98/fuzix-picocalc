/*
 * fm: a file manager with two panes
 *
 * Written for the PicoCalc. Copying, moving and deleting is done by cp, mv and
 * rm: this shows what is there, asks, and looks that nothing gets lost.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <dirent.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/wait.h>

#define MAXPATH	256
#define MAXCOLS	250
#define MOST	4000		/* files in a pane */

struct ent {
	char *name;
	unsigned long size;
	unsigned short mode;	/* of what a link points to, if it is a directory */
	char mark;
	char link;
};

struct pane {
	char path[MAXPATH];
	struct ent *e;
	char *names;
	int n, cur, top;
	int marks;
};

static struct pane pane[2], *p = pane;
#define OTHER	(p == pane ? pane + 1 : pane)

static int rows = 24, cols = 80;
static int high, wide;			/* of a pane */
static int hidden;			/* show names with a dot in front */
static struct termios oldterm;
static int termset;
static volatile char stopped, resized;
static char newsize;			/* seen, but not drawn yet */
static char message[MAXCOLS + 1];
static char word[NAME_MAX + 1];		/* looked for */

/* ---- The terminal ---- */

static char out[256];
static int nout;

static void flush(void)
{
	char *b = out;
	int n;

	while (nout > 0) {
		n = write(1, b, nout);
		if (n <= 0 && errno != EINTR)
			break;
		if (n > 0) {
			b += n;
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

static void go(int row, int col)
{
	char b[24];

	sprintf(b, "\033[%d;%dH", row + 1, col + 1);
	put(b);
}

/* What is on the screen now, so that only what is new gets sent. The next
   character goes to the pen, and the cursor of the terminal may be elsewhere. */
static unsigned short *scr;
static int penrow, pencol, atrow = -1, atcol;
static char rev, termrev;

static void at(int row, int col)
{
	penrow = row;
	pencol = col;
}

static void cell(char c)
{
	unsigned short v = (unsigned char)c | (rev ? 256 : 0), *p;

	if (penrow < rows && pencol < cols) {
		p = scr + penrow * cols + pencol;
		if (*p != v) {
			*p = v;
			if (atrow != penrow || atcol != pencol)
				go(penrow, pencol);
			if (rev != termrev)
				put(rev ? "\033[7m" : "\033[0m");
			termrev = rev;
			putch(c);
			atrow = penrow;
			atcol = pencol + 1;
		}
	}
	pencol++;
}

/* A name in just so many columns: a long one loses its middle */
static void putname(const char *s, int w)
{
	int n = strlen(s), i;

	for (i = 0; i < w; i++) {
		char c = ' ';

		if (n <= w) {
			if (i < n)
				c = s[i];
		} else if (i == w / 2)
			c = '~';
		else
			c = i < w / 2 ? s[i] : s[n - w + i];
		cell((c & 0x7F) < ' ' || c == 127 ? '?' : c);
	}
}

static void getsize(void)
{
	struct winsize ws;

	if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 1 && ws.ws_col > 0) {
		rows = ws.ws_row;
		cols = ws.ws_col;
	}
	if (rows < 6)
		rows = 6;
	if (cols > MAXCOLS)
		cols = MAXCOLS;
	if (cols < 30)
		cols = 30;
	high = rows - 3;
	wide = (cols - 1) / 2;
}

static void quit(int code);

/* Start with an empty screen: at first, for a new size, after another program */
static void empty(void)
{
	int i;

	getsize();
	free(scr);
	scr = malloc(rows * cols * sizeof(*scr));
	if (scr == NULL)
		quit(1);
	for (i = 0; i < rows * cols; i++)
		scr[i] = ' ';
	put("\033[0m\033[H\033[J");
	atrow = -1;
	termrev = rev = newsize = 0;
}

/* The rest of the row */
static void rest(void)
{
	int col = pencol;

	while (pencol < cols - 1)
		cell(' ');
	pencol = col;
}

static void onresize(int sig)
{
	resized = 1;
	signal(SIGWINCH, onresize);
}

static void setterm(void)
{
	struct termios t = oldterm;

	t.c_lflag &= ~(ICANON | ECHO);
	t.c_iflag &= ~(ICRNL | INLCR);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(0, TCSANOW, &t);
	termset = 1;
}

static void restore(void)
{
	if (termset) {
		put("\033[0m");
		go(rows - 1, 0);
		put("\033[K");
		flush();
		tcsetattr(0, TCSANOW, &oldterm);
	}
	termset = 0;
}

static void quit(int code)
{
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

/* a key, or -1 if none comes within a tenth of a second */
static int soon(void)
{
	struct termios t;
	unsigned char c;
	int n;

	tcgetattr(0, &t);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 1;
	tcsetattr(0, TCSANOW, &t);
	n = read(0, &c, 1);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(0, TCSANOW, &t);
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
#define ESC	27

static int key(void)
{
	/* The function keys of a PC are those of the well known managers */
	static const char fkey[] = "??vecmkd?q";
	unsigned char c;
	int n, v = 0;

	if (atrow != penrow || atcol != pencol) {
		go(penrow, pencol);
		atrow = penrow;
		atcol = pencol;
	}
	flush();
	do {
		if (resized) {
			resized = 0;
			newsize = 1;
			return RESIZED;
		}
		n = read(0, &c, 1);
		if (n < 0 && errno == EINTR) {
			if (stopped) {
				stopped = 0;
				return ESC;
			}
			continue;
		}
		if (n <= 0)
			quit(1);
	} while (n != 1);
	if (c != ESC)
		return c;
	n = soon();
	if (n == 'O') {
		n = soon();
		if (n >= 'P' && n <= 'S')
			return fkey[n - 'P'];
	} else if (n == '[') {
		while ((n = soon()) >= '0' && n <= '9')
			v = (v * 10 + n - '0') % 100;
		if (v && n != '~')
			return NOKEY;
	}
	switch (n) {
	case -1: return ESC;
	case 'A': return UP;
	case 'B': return DOWN;
	case 'C': return RIGHT;
	case 'D': return LEFT;
	case 'H': return HOME;
	case 'F':
	case 'N': return END;
	case 'M': return DELETE;
	case '~':
		if (v >= 11 && v <= 15)
			return fkey[v - 11];
		if (v >= 17 && v <= 21)
			return fkey[v - 12];
		switch (v) {
		case 1:
		case 7: return HOME;
		case 3: return DELETE;
		case 4:
		case 8: return END;
		case 5: return PAGEUP;
		case 6: return PAGEDOWN;
		}
	}
	return NOKEY;
}

/* ---- What is in a directory ---- */

static int join(char *to, const char *dir, const char *name)
{
	int n = strlen(dir);

	if (n + strlen(name) + 2 > MAXPATH) {
		strcpy(message, "That path is too long");
		return -1;
	}
	strcpy(to, dir);
	if (n && to[n - 1] != '/')
		to[n++] = '/';
	strcpy(to + n, name);
	return 0;
}

/* Take the last part off. Returns it, or NULL at the top */
static char *parent(char *path)
{
	static char last[NAME_MAX + 1];
	char *s = strrchr(path, '/');

	if (s == NULL || s[1] == 0)
		return NULL;
	strncpy(last, s + 1, NAME_MAX);
	if (s == path)
		s++;
	*s = 0;
	return last;
}

static int isdir(const struct ent *e)
{
	return S_ISDIR(e->mode);
}

static int order(const void *a, const void *b)
{
	const struct ent *x = a, *y = b;

	if (isdir(x) != isdir(y))
		return isdir(x) ? -1 : 1;
	return strcmp(x->name, y->name);
}

static int skip(const char *s)
{
	if (*s != '.')
		return 0;
	return !hidden || s[1] == 0 || (s[1] == '.' && s[2] == 0);
}

static void find(struct pane *q, const char *name)
{
	int i;

	for (i = 0; i < q->n; i++)
		if (strcmp(q->e[i].name, name) == 0) {
			q->cur = i;
			return;
		}
}

/* Returns -1 if it cannot be read, and then the pane is as it was */
static int load(struct pane *q, const char *path, const char *at)
{
	char full[MAXPATH], keep[NAME_MAX + 1];
	struct dirent *d;
	struct stat s;
	struct ent *e;
	char *names, *s1;
	unsigned bytes = 3;
	int n = 1, i = 0, l;
	DIR *dir = opendir(path);

	if (dir == NULL) {
		snprintf(message, sizeof(message), "%s: %s", path, strerror(errno));
		return -1;
	}
	while ((d = readdir(dir)) != NULL)
		if (!skip(d->d_name) && n < MOST) {
			n++;
			bytes += strlen(d->d_name) + 1;
		}
	e = malloc(n * sizeof(*e));
	names = malloc(bytes);
	if (e == NULL || names == NULL) {
		free(e);
		free(names);
		closedir(dir);
		strcpy(message, "Not enough memory for this directory");
		return -1;
	}
	s1 = names;
	if (path[1]) {			/* the way up is always the first */
		memset(e, 0, sizeof(*e));
		e->name = s1;
		e->mode = S_IFDIR;
		strcpy(s1, "..");
		s1 += 3;
		i = 1;
	}
	rewinddir(dir);
	while (i < n && (d = readdir(dir)) != NULL) {
		l = strlen(d->d_name) + 1;
		/* there may be more than a moment ago */
		if (skip(d->d_name) || s1 + l > names + bytes)
			continue;
		memset(e + i, 0, sizeof(*e));
		if (join(full, path, d->d_name) == 0 && lstat(full, &s) == 0) {
			e[i].size = s.st_size;
			e[i].mode = s.st_mode;
			if (S_ISLNK(s.st_mode)) {
				e[i].link = 1;
				if (stat(full, &s) == 0)
					e[i].mode = s.st_mode;
			}
		}
		e[i].name = s1;
		strcpy(s1, d->d_name);
		s1 += l;
		i++;
	}
	closedir(dir);
	*keep = 0;
	if (at)
		strncpy(keep, at, NAME_MAX), keep[NAME_MAX] = 0;
	free(q->e);
	free(q->names);
	q->e = e;
	q->names = names;
	q->n = i;
	q->marks = 0;
	if (path != q->path) {
		strcpy(q->path, path);
		q->cur = q->top = 0;
	}
	l = path[1] ? 1 : 0;
	qsort(e + l, i - l, sizeof(*e), order);
	if (q->cur >= i)
		q->cur = i ? i - 1 : 0;
	if (*keep)
		find(q, keep);
	return 0;
}

/* Read a pane again. If its directory has gone, the next one up */
static void again(struct pane *q)
{
	char at[NAME_MAX + 1];
	struct stat s;

	*at = 0;
	if (q->cur < q->n)
		strcpy(at, q->e[q->cur].name);
	while (stat(q->path, &s) || !S_ISDIR(s.st_mode)) {
		char *l = parent(q->path);

		if (l == NULL)
			break;
		strcpy(at, l);
	}
	load(q, q->path, at);
}

static void both(void)
{
	again(pane);
	again(pane + 1);
}

/* ---- The screen ---- */

static void sizetext(char *b, const struct ent *e)
{
	unsigned long n = e->size;

	if (isdir(e))
		strcpy(b, "/");
	else if (!S_ISREG(e->mode))
		strcpy(b, e->link ? "link" : "dev");
	else if (n < 10000)
		sprintf(b, "%lu", n);
	else if (n < 10000 * 1024UL)
		sprintf(b, "%luK", n >> 10);
	else
		sprintf(b, "%luM", n >> 20);
}

static void drawline(struct pane *q, int i)
{
	int row = i - q->top, on = q == p && i == q->cur;
	char b[16];

	if (row < 0 || row >= high)
		return;
	at(row + 1, q == pane ? 0 : wide + 1);
	if (i >= q->n) {
		putname("", wide);
		return;
	}
	rev = on;
	cell(q->e[i].mark ? '*' : ' ');
	putname(q->e[i].name, wide - 7);
	sizetext(b, q->e + i);
	putname("", 6 - strlen(b));
	putname(b, strlen(b));
	rev = 0;
}

static void drawpane(struct pane *q)
{
	int i;

	if (q->cur < q->top)
		q->top = q->cur;
	if (q->cur >= q->top + high)
		q->top = q->cur - high + 1;
	/* use all of the window after it grew */
	if (q->top && q->top + high > q->n)
		q->top = q->n > high ? q->n - high : 0;
	at(0, q == pane ? 0 : wide + 1);
	rev = q == p;
	putname(q->path, wide);
	rev = 0;
	for (i = 0; i < high; i++)
		drawline(q, q->top + i);
}

static void bottom(void)
{
	static const char rwx[] = "rwxrwxrwx";
	char full[MAXPATH], b[MAXCOLS + 1];
	struct stat s;
	struct tm *t;
	int i;

	*b = 0;
	if (p->marks)
		sprintf(b, "%d marked", p->marks);
	else if (p->n && join(full, p->path, p->e[p->cur].name) == 0 && lstat(full, &s) == 0) {
		t = localtime(&s.st_mtime);
		for (i = 0; i < 9; i++)
			b[i] = s.st_mode & (0400 >> i) ? rwx[i] : '-';
		sprintf(b + 9, " %u %lu ", (unsigned)s.st_uid, (unsigned long)s.st_size);
		if (t)
			sprintf(b + strlen(b), "%04d-%02d-%02d %02d:%02d", t->tm_year + 1900,
				t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min);
	}
	at(rows - 2, 0);
	putname(b, cols - 1);
	at(rows - 1, 0);
	putname(*message ? message : cols < 60 ? "c copy m move d delete ? help q quit" :
		"Tab other pane  Space mark  c copy  m move  d delete  ? help  q quit", cols - 1);
	*message = 0;
}

static void drawall(void)
{
	int i;

	if (newsize)
		empty();
	drawpane(pane);
	for (i = 0; i <= high; i++) {
		at(i, wide);
		cell('|');
	}
	drawpane(pane + 1);
	bottom();
}

/* The cursor to another place. Draws no more than it must */
static void moveto(int to)
{
	int old = p->cur;

	if (to >= p->n)
		to = p->n - 1;
	if (to < 0)
		to = 0;
	p->cur = to;
	if (to < p->top || to >= p->top + high)
		drawpane(p);
	else {
		drawline(p, old);
		drawline(p, to);
	}
	bottom();
}

/* ---- Questions ---- */

static void say(const char *s)
{
	at(rows - 1, 0);
	putname(s, cols - 1);
	flush();
}

/* One key of these. Esc is always an answer, and so is any other: 0 */
static int ask(const char *question, const char *name, const char *answers)
{
	int k, w = cols - 1 - strlen(question) - strlen(answers) - 4;

	if (w < 8)
		w = 8;
	if (w > (int)strlen(name))
		w = strlen(name);
	at(rows - 1, 0);
	putname(question, strlen(question));
	putname(name, w);
	putname("? (", 3);
	putname(answers, strlen(answers));
	putname(")", 1);
	rest();
	do
		k = key();
	while (k == RESIZED);
	if (k > 255 || k == ESC || k == 0 || strchr(answers, k) == NULL)
		return 0;
	return k;
}

/* A line to type, with something in it. Returns 0 if there is none */
static int line(const char *question, char *b, int max)
{
	int n = strlen(b), w, k;

	for (;;) {
		at(rows - 1, 0);
		putname(question, strlen(question));
		w = cols - 2 - strlen(question);
		k = n > w ? n - w : 0;
		putname(b + k, n - k);
		rest();
		k = key();
		if (k == ESC)
			return 0;
		if (k == '\r' || k == '\n')
			return n > 0;
		if (k == 8 || k == 127 || k == DELETE) {
			if (n)
				b[--n] = 0;
		} else if (k == 21)
			b[n = 0] = 0;
		else if (k >= ' ' && k < 256 && n < max - 1) {
			b[n++] = k;
			b[n] = 0;
		}
	}
}

/* ---- Other programs ---- */

/* Run it with the whole screen, in the directory of the pane */
static void screen(char **argv, int pause)
{
	pid_t pid;
	int st;

	go(rows - 1, 0);
	restore();
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		signal(SIGINT, SIG_DFL);
		signal(SIGQUIT, SIG_DFL);
		if (chdir(p->path))
			_exit(126);
		execvp(argv[0], argv);
		write(2, "Cannot start it\n", 16);
		_exit(127);
	}
	if (pid == -1)
		snprintf(message, sizeof(message), "Cannot start %s: %s", argv[0], strerror(errno));
	else {
		while (waitpid(pid, &st, 0) == -1 && errno == EINTR)
			;
		if (pause || (WIFEXITED(st) && WEXITSTATUS(st) >= 126)) {
			put("\r\n[press a key]");
			setterm();
			key();
		}
	}
	setterm();
	stopped = 0;
	both();
	empty();
}

/* Run cp, mv or rm. What it has to say goes to the message. */
static int quiet(const char *cmd, const char *opt, const char *a, const char *b)
{
	char *argv[5], c[64];
	int fd[2], st = -1, i = 0, n, j, got = 0;
	pid_t pid;

	argv[i++] = (char *)cmd;
	if (opt)
		argv[i++] = (char *)opt;
	argv[i++] = (char *)a;
	if (b)
		argv[i++] = (char *)b;
	argv[i] = NULL;
	if (pipe(fd)) {
		strcpy(message, strerror(errno));
		return -1;
	}
	pid = fork();
	if (pid == 0) {
		signal(SIGINT, SIG_DFL);
		dup2(fd[1], 1);
		dup2(fd[1], 2);
		close(fd[0]);
		close(fd[1]);
		close(0);
		open("/dev/null", O_RDONLY);
		execvp(cmd, argv);
		_exit(127);
	}
	close(fd[1]);
	if (pid == -1)
		strcpy(message, strerror(errno));
	else {
		/* the first line, and the rest to nowhere */
		while ((n = read(fd[0], c, sizeof(c))) > 0 || (n < 0 && errno == EINTR))
			for (j = 0; j < n; j++) {
				if (c[j] == '\n')
					got = MAXCOLS;
				if (got < MAXCOLS) {
					message[got++] = c[j];
					message[got] = 0;
				}
			}
		while (waitpid(pid, &st, 0) == -1 && errno == EINTR)
			;
		if (st && !*message)
			snprintf(message, sizeof(message), "%s did not work", cmd);
	}
	close(fd[0]);
	return st;
}

/* ---- Copy, move, delete ---- */

/* Is directory "in" the one that s is of, or somewhere below it? */
static int inside(const char *in, const struct stat *s)
{
	char b[MAXPATH + 3];
	struct stat t;

	strcpy(b, in);
	for (;;) {
		if (stat(b, &t))
			return 1;	/* do not go on without knowing */
		if (t.st_dev == s->st_dev && t.st_ino == s->st_ino)
			return 1;
		if (parent(b) == NULL)
			return 0;
	}
}

/* Make a path from what was typed, without . and .. in it */
static int whole(char *to, const char *typed)
{
	char b[MAXPATH], *s, *e;

	if (*typed == '/')
		strcpy(to, "/");
	else
		strcpy(to, p->path);
	strcpy(b, typed);
	for (s = b; *s; s = e) {
		while (*s == '/')
			s++;
		for (e = s; *e && *e != '/'; e++)
			;
		if (*e)
			*e++ = 0;
		if (*s == 0 || strcmp(s, ".") == 0)
			continue;
		if (strlen(s) > NAME_MAX) {
			strcpy(message, "That name is too long");
			return -1;
		}
		if (strcmp(s, "..") == 0)
			parent(to);
		else {
			char c[MAXPATH];

			if (join(c, to, s))
				return -1;
			strcpy(to, c);
		}
	}
	return 0;
}

static char *what(char *b)
{
	if (p->marks)
		sprintf(b, "%d marked", p->marks);
	else
		strcpy(b, p->e[p->cur].name);
	return b;
}

/* The next one to work on, from i on, or -1 */
static int next(int i)
{
	if (p->marks == 0)
		return i <= p->cur ? p->cur : -1;
	for (; i < p->n; i++)
		if (p->e[i].mark)
			return i;
	return -1;
}

static int nothing(void)
{
	if (p->marks || (p->n && strcmp(p->e[p->cur].name, "..")))
		return 0;
	strcpy(message, "Go to a file or directory first");
	return 1;
}

/* /bin, /etc and so on: without them nothing works */
static int precious(void)
{
	int i;

	if (p->path[1])
		return 0;
	for (i = 0; (i = next(i)) >= 0; i++)
		if (isdir(p->e + i)) {
			strcpy(message, "Not the directories in /. Use mv or rm for that");
			return 1;
		}
	return 0;
}

static void carry(int move)
{
	char typed[MAXPATH], dest[MAXPATH], from[MAXPATH], to[MAXPATH], b[NAME_MAX + 32];
	char into[MAXPATH];
	struct stat s, t;
	int i, todir, all = 0, k, bad = 0, done = 0, total;
	char *name, first[sizeof(message)];

	if (nothing() || (move && precious()))
		return;
	strcpy(typed, OTHER->path);
	sprintf(b, "%s ", move ? "Move" : "Copy");
	what(b + 5);
	/* room for the place */
	if ((int)strlen(b) > cols / 2)
		strcpy(b + cols / 2 - 1, "~");
	strcat(b, " to: ");
	if (!line(b, typed, sizeof(typed)) || whole(dest, typed))
		return;
	todir = stat(dest, &t) == 0 && S_ISDIR(t.st_mode);
	strcpy(into, dest);
	if (!todir) {
		if (p->marks > 1 || typed[strlen(typed) - 1] == '/') {
			strcpy(message, "There is no such directory");
			return;
		}
		parent(into);
		if (stat(into, &t) || !S_ISDIR(t.st_mode)) {
			strcpy(message, "There is no such directory");
			return;
		}
	}
	total = p->marks ? p->marks : 1;
	*first = 0;
	stopped = 0;
	for (i = 0; !stopped && (i = next(i)) >= 0; i++) {
		name = p->e[i].name;
		*message = 0;
		if (join(from, p->path, name) || (todir ? join(to, dest, name) : (strcpy(to, dest), 0)))
			goto wrong;
		if (lstat(from, &s)) {
			snprintf(message, sizeof(message), "%s: %s", name, strerror(errno));
			goto wrong;
		}
		if (S_ISDIR(s.st_mode) && inside(into, &s)) {
			snprintf(message, sizeof(message), "%s cannot go into itself", name);
			goto wrong;
		}
		if (lstat(to, &t) == 0) {
			if (t.st_dev == s.st_dev && t.st_ino == s.st_ino) {
				snprintf(message, sizeof(message), "%s is that same file", name);
				goto wrong;
			}
			if (S_ISDIR(s.st_mode) || S_ISDIR(t.st_mode)) {
				/* mixing two directories is for those who type cp -r */
				snprintf(message, sizeof(message), "%s: there is a %s of that name", name,
					S_ISDIR(t.st_mode) ? "directory" : "file");
				goto wrong;
			}
			if (!all) {
				k = ask("There already. Replace ", name, total > 1 ? "y/n/all" : "y/n");
				if (k == 'a')
					all = 1;
				else if (k == 'n')
					continue;
				else if (k != 'y')
					break;
			}
		}
		if (total > 1)
			sprintf(b, "%d of %d: ", done + bad + 1, total);
		else
			strcpy(b, move ? "Moving " : "Copying ");
		strcat(b, name);
		say(b);
		if (move ? quiet("mv", "-f", from, to) : quiet("cp", "-a", from, to))
			goto wrong;
		done++;
		continue;
	wrong:
		bad++;
		if (*first == 0)
			strcpy(first, message);
	}
	if (stopped)
		strcpy(message, "Stopped. The last one may not be complete");
	else if (bad > 1)
		snprintf(message, sizeof(message), "%d did not work. %s", bad, first);
	else if (bad)
		strcpy(message, first);
	else if (done)
		sprintf(message, "%d %s", done, move ? "moved" : "copied");
	stopped = 0;
}

static void delete(void)
{
	char from[MAXPATH], b[NAME_MAX + 32], first[sizeof(message)];
	int i, bad = 0, done = 0, dirs = 0;

	if (nothing() || precious())
		return;
	for (i = 0; (i = next(i)) >= 0; i++)
		if (isdir(p->e + i) && !p->e[i].link)
			dirs++;
	what(b);
	if (dirs)
		strcat(b, p->marks > 1 ? ", and all in the directories" : " and all that is in it");
	if (ask("Delete ", b, "y/n") != 'y')
		return;
	*first = 0;
	stopped = 0;
	for (i = 0; !stopped && (i = next(i)) >= 0; i++) {
		*message = 0;
		if (join(from, p->path, p->e[i].name) == 0) {
			sprintf(b, "Deleting %s", p->e[i].name);
			say(b);
			if (isdir(p->e + i) && !p->e[i].link) {
				if (quiet("rm", "-r", from, NULL) == 0) {
					done++;
					continue;
				}
			} else if (unlink(from) == 0) {
				done++;
				continue;
			} else
				snprintf(message, sizeof(message), "%s: %s", p->e[i].name, strerror(errno));
		}
		bad++;
		if (*first == 0)
			strcpy(first, message);
	}
	if (stopped)
		strcpy(message, "Stopped");
	else if (bad)
		strcpy(message, first);
	else
		sprintf(message, "%d deleted", done);
	stopped = 0;
}

/* ---- And the rest ---- */

static void into(void)
{
	struct ent *e = p->e + p->cur;
	char to[MAXPATH], *last;

	if (p->n == 0)
		return;
	if (strcmp(e->name, "..") == 0) {
		strcpy(to, p->path);
		last = parent(to);
		load(p, to, last);
	} else if (join(to, p->path, e->name) == 0)
		load(p, to, NULL);
}

static void up(void)
{
	char to[MAXPATH], *last;

	strcpy(to, p->path);
	last = parent(to);
	if (last)
		load(p, to, last);
}

static void show(const char *with)
{
	char *argv[3], from[MAXPATH];

	if (p->n == 0 || isdir(p->e + p->cur)) {
		strcpy(message, "That is a directory");
		return;
	}
	/* a device may never end */
	if (!S_ISREG(p->e[p->cur].mode)) {
		strcpy(message, "That is not a normal file");
		return;
	}
	if (join(from, p->path, p->e[p->cur].name))
		return;
	argv[0] = (char *)with;
	argv[1] = from;
	argv[2] = NULL;
	screen(argv, 0);
}

static void search(int from)
{
	int i, j;

	for (i = 0; i < p->n; i++) {
		j = (from + i) % p->n;
		if (strstr(p->e[j].name, word)) {
			moveto(j);
			return;
		}
	}
	strcpy(message, "Not here");
}

static void help(void)
{
	static const char *const text[] = {
		"Tab       the other pane",
		"Enter     into a directory, or show a file",
		"Left      up to the directory above",
		"Space     mark it, for c, m and d",
		"* or a    mark all files, or none",
		"c   F5    copy",
		"m   F6    move, or give another name",
		"d   F8    delete",
		"k   F7    make a directory",
		"v   F3    show with less",
		"e   F4    change with vi, or $EDITOR",
		"/  n      go to a name, the next one",
		".         show hidden names, or not",
		"=         the other pane to this place",
		"!         run a command here",
		"s         a shell here",
		"r         read again",
		"q   F10   the end",
	};
	int i, r = 0, n = sizeof(text) / sizeof(*text);

	for (i = 0; r < rows - 1; r++, i++) {
		at(r, 0);
		putname(i < n ? text[i] : "", cols);
		if (r == rows - 2 && i < n - 1) {
			say("[more: press a key]");
			key();
			r = -1;
		}
	}
	say("[press a key]");
	key();
}

static void mark(int i, int on)
{
	if (strcmp(p->e[i].name, "..") == 0 || p->e[i].mark == on)
		return;
	p->e[i].mark = on;
	p->marks += on ? 1 : -1;
}

int main(int argc, char *argv[])
{
	static char cmd[MAXPATH], b[MAXPATH], typed[MAXPATH];
	char *run[4], *s;
	int k, i, on;

	if (argc > 3 || (argc > 1 && argv[1][0] == '-')) {
		fputs("usage: fm [directory [directory]]\n", stderr);
		return 1;
	}
	if (!isatty(1) || tcgetattr(0, &oldterm)) {
		fputs("fm: needs a terminal\n", stderr);
		return 1;
	}
	/* What a name is relative to */
	if (getcwd(p->path, MAXPATH) == NULL)
		strcpy(p->path, "/");
	for (i = 1; i >= 0; i--) {	/* the first pane last: this changes that path */
		s = argc > i + 1 ? argv[i + 1] : ".";
		if (strlen(s) >= MAXPATH || whole(cmd, s) || load(pane + i, cmd, NULL)) {
			fprintf(stderr, "fm: %s\n", *message ? message : "name too long");
			return 1;
		}
	}
	*cmd = 0;
	signal(SIGINT, onsignal);
	signal(SIGTERM, onsignal);
	signal(SIGHUP, onsignal);
	signal(SIGQUIT, SIG_IGN);
	signal(SIGWINCH, onresize);
	setterm();
	empty();
	drawall();
	for (;;) {
		k = key();
		switch (k) {
		case UP: moveto(p->cur - 1); continue;
		case DOWN: moveto(p->cur + 1); continue;
		case PAGEUP:
		case 2: moveto(p->cur - high + 1); continue;
		case PAGEDOWN:
		case 6: moveto(p->cur + high - 1); continue;
		case HOME:
		case 'g': moveto(0); continue;
		case END:
		case 'G': moveto(p->n - 1); continue;
		case '\t':
			p = OTHER;
			drawpane(pane);
			drawpane(pane + 1);
			bottom();
			continue;
		case ' ':
			if (p->n)
				mark(p->cur, !p->e[p->cur].mark);
			moveto(p->cur + 1);
			continue;
		case '*':
		case 'a':
			on = p->marks == 0;
			for (i = 0; i < p->n; i++)
				mark(i, on && !isdir(p->e + i));
			break;
		case '\r':
		case '\n':
		case RIGHT:
			if (p->n && !isdir(p->e + p->cur)) {
				if (k != RIGHT)
					show("less");
			} else
				into();
			break;
		case LEFT:
		case 8:
		case 127: up(); break;
		case 'v': show("less"); break;
		case 'e':
			s = getenv("EDITOR");
			show(s && *s ? s : "vi");
			break;
		case 'c':
		case 'm':
			carry(k == 'm');
			both();
			break;
		case 'd':
		case DELETE:
			delete();
			both();
			break;
		case 'k':
			*typed = 0;
			if (line("Make directory: ", typed, sizeof(typed)) && whole(b, typed) == 0) {
				if (mkdir(b, 0777))
					snprintf(message, sizeof(message), "%s: %s", typed, strerror(errno));
				both();
				if (strchr(typed, '/') == NULL)
					find(p, typed);
			}
			break;
		case '/':
			*b = 0;
			if (line("Go to: ", b, sizeof(word))) {
				strcpy(word, b);
				search(p->cur);
			}
			break;
		case 'n':
			if (*word)
				search(p->cur + 1);
			break;
		case '.':
			hidden = !hidden;
			both();
			break;
		case '=':
			load(OTHER, p->path, NULL);
			break;
		case '!':
			if (line("Command: ", cmd, sizeof(cmd))) {
				run[0] = "sh";
				run[1] = "-c";
				run[2] = cmd;
				run[3] = NULL;
				screen(run, 1);
			}
			break;
		case 's':
			s = getenv("SHELL");
			run[0] = s && *s ? s : "sh";
			run[1] = NULL;
			screen(run, 0);
			break;
		case 'r':
		case 12: both(); break;
		case '?':
		case 'h': help(); break;
		case 'q': quit(0);
		case RESIZED: break;
		default: continue;
		}
		drawall();
	}
}
