/*
 *	The Tab key: complete the name of a command or a file.
 *
 *	The first Tab adds what all the possible names have in common. If that
 *	is nothing, a second one lists them. No malloc: the shell has its own
 *	idea of the break.
 */

#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <syscalls.h>
#include <readline/readline.h>

extern const char *complete_path(void);
extern const char *complete_builtin(int n);

#define NAMELEN	30
#define MAXWORD	160
#define MAXNAME	256

static char word[MAXWORD + NAMELEN + 2];	/* as typed, without its quotes */
static char pool[2560];		/* the names, */
static unsigned short at[MAXNAME];	/* sorted */
static int names, used, lost;
static char first[NAMELEN + 1];	/* the first one found, */
static int common;		/* and how much of it the others share */

static const char *const before_command[] = {
	"if", "then", "else", "elif", "while", "until", "do", "{", "exec", "time", 0
};

static int starts_command(void)
{
	const char *const *p = before_command;

	while (*p)
		if (!strcmp(*p++, word))
			return 1;
	return 0;
}

/* Is it one of the characters that mean something to the shell? */
static int special(char c)
{
	return c == ' ' || strchr("\"'\\$*?[]|&;<>()`#^", c) != 0;
}

static void add_name(const char *s)
{
	int lo = 0, hi = names, n, len = strlen(s);

	if (!*first) {
		strcpy(first, s);
		common = len;
	}
	for (n = 0; n < common && s[n] == first[n]; n++);
	common = n;

	while (lo < hi) {
		int mid = (lo + hi) / 2;
		int d = strcmp(s, pool + at[mid]);
		if (d == 0)
			return;
		if (d < 0)
			hi = mid;
		else
			lo = mid + 1;
	}
	if (names == MAXNAME || used + len + 1 > (int)sizeof(pool)) {
		lost++;
		return;
	}
	memmove(at + lo + 1, at + lo, (names - lo) * sizeof(at[0]));
	at[lo] = used;
	names++;
	strcpy(pool + used, s);
	used += len + 1;
}

/* What is in a directory and starts with name. If path is set, only what can be
   run: it is the directory, n long, with room for a name after it. */
static void scan(const char *dir, const char *name, char *path, int n)
{
	struct __dirent d;
	char s[NAMELEN + 1];
	struct stat st;
	int len = strlen(name);
	int fd = open(dir, O_RDONLY);

	if (fd == -1)
		return;
	if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
		while (_getdirent(fd, &d, 32) == 32) {
			memcpy(s, d.d_name, NAMELEN);
			s[NAMELEN] = 0;
			if (!*s || strncmp(s, name, len))
				continue;
			if (*s == '.' && *name != '.')
				continue;
			if ((!strcmp(s, ".") || !strcmp(s, "..")) && strcmp(name, ".."))
				continue;
			if (path) {
				strcpy(path + n, s);
				if (stat(path, &st) || !S_ISREG(st.st_mode) || !(st.st_mode & 0111))
					continue;
			}
			add_name(s);
		}
	}
	close(fd);
}

static void scan_commands(const char *name)
{
	static char dir[MAXWORD + NAMELEN + 2];
	const char *p = complete_path();
	int i, n;

	for (i = 0; complete_builtin(i); i++)
		if (!strncmp(complete_builtin(i), name, strlen(name)))
			add_name(complete_builtin(i));
	do {
		for (n = 0; *p && *p != ':'; p++)
			if (n < MAXWORD - 1)
				dir[n++] = *p;
		if (n == 0)
			dir[n++] = '.';
		dir[n] = 0;
		if (dir[0] == '/')
			/* Only commands live there, so save the time */
			scan(dir, name, 0, 0);
		else {
			static char path[MAXWORD + NAMELEN + 2];
			strcpy(path, dir);
			path[n] = '/';
			scan(dir, name, path, n + 1);
		}
	} while (*p++);
}

static void show(void)
{
	static char line[256];
	struct winsize w;
	int width = 80, height = 24;
	int col = 0, cols, rows, n, r, i;

	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_col > 8 && w.ws_row > 4) {
		width = w.ws_col;
		height = w.ws_row;
	}
	if (width > (int)sizeof(line) - 1)
		width = sizeof(line) - 1;
	for (i = 0; i < names; i++) {
		n = strlen(pool + at[i]);
		if (n > col)
			col = n;
	}
	col += 2;
	/* The last column of the screen stays empty */
	cols = (width + 1) / col;
	if (cols < 1)
		cols = 1;
	n = names;
	if (n > cols * (height - 3))
		n = cols * (height - 3);
	rows = (n + cols - 1) / cols;
	write(2, "\n", 1);
	for (r = 0; r < rows; r++) {
		int len = 0;
		for (i = r; i < n; i += rows) {
			const char *s = pool + at[i];
			int c = i / rows * col;
			while (len < c)
				line[len++] = ' ';
			while (*s && len < width - 1) {
				line[len++] = (unsigned char)*s < 32 ? '?' : *s;
				s++;
			}
		}
		line[len++] = '\n';
		write(2, line, len);
	}
	n = names - n + lost;
	if (n) {
		char num[8], *p = num + 7;
		*p = 0;
		do
			*--p = '0' + n % 10;
		while ((n /= 10) != 0);
		write(2, "and ", 4);
		write(2, p, strlen(p));
		write(2, " more\n", 6);
	}
}

int complete(const char *line, size_t len, int again, char *add, size_t max)
{
	const char *end = line + len;
	int n = 0;		/* length of word */
	int in = 0;		/* in a word */
	int command = 1;	/* it is where a command goes */
	int file = 0;		/* it follows a < or > */
	int assign = 0;		/* it was name=something */
	int unknown = 0;	/* only the shell can tell what it is */
	char quote = 0, last = 0, c;
	const char *name;
	char *slash;
	struct stat st;
	int have, one;
	size_t out = 0;

	while (line < end) {
		c = *line++;
		if (quote) {
			if (c == quote) {
				quote = 0;
				continue;
			}
			if (quote == '"') {
				if (c == '$' || c == '`')
					unknown = 1;
				else if (c == '\\' && line < end &&
					 (*line == '"' || *line == '\\' || *line == '$' || *line == '`'))
					c = *line++;
			}
		} else if (c == '\\') {
			if (line == end)
				return RL_TAB_NONE;
			c = *line++;
		} else if (c == '"' || c == '\'') {
			quote = c;
			in = 1;
			last = 0;
			continue;
		} else if (c == ' ' || c == '\t') {
			if (in) {
				word[n] = 0;
				if (file)
					file = 0;
				else if (command)
					command = assign || starts_command();
			}
			n = in = assign = unknown = 0;
			last = c;
			continue;
		} else if (c == '<' || c == '>') {
			/* A number before it is not a word */
			n = in = assign = unknown = 0;
			file = 1;
			last = c;
			continue;
		} else if (strchr(";|&()`^", c)) {
			n = in = assign = unknown = 0;
			/* 2>&1 */
			if (c != '&' || (last != '>' && last != '<')) {
				command = 1;
				file = 0;
			}
			last = c;
			continue;
		} else if (c == '=') {
			/* name=file, for the shell and for such as dd */
			assign = 1;
			n = unknown = 0;
			in = 1;
			last = c;
			continue;
		} else if (strchr("$*?[", c))
			unknown = 1;
		in = 1;
		last = c;
		if (n == MAXWORD - 1)
			return RL_TAB_NONE;
		word[n++] = c;
	}
	word[n] = 0;
	if (unknown)
		return RL_TAB_NONE;

	names = used = lost = common = 0;
	*first = 0;
	slash = strrchr(word, '/');
	name = slash ? slash + 1 : word;
	command = command && !file && !assign && !slash;
	if (command)
		scan_commands(name);
	else if (!slash)
		scan(".", name, 0, 0);
	else {
		static char dir[MAXWORD];
		n = slash == word ? 1 : slash - word;
		memcpy(dir, word, n);
		dir[n] = 0;
		scan(dir, name, 0, 0);
	}
	if (names == 0)
		return RL_TAB_NONE;

	have = strlen(name);
	one = names == 1 && !lost;
	if (!one && common == have) {
		if (!again)
			return RL_TAB_NONE;
		show();
		return RL_TAB_SHOWN;
	}
	/* The rest of the name, and quoted if it has to be */
	for (n = have; n < common; n++) {
		c = first[n];
		if ((unsigned char)c < 32 || c == 127 || (quote == '\'' && c == '\'') || out + 4 > max)
			return RL_TAB_NONE;
		if (quote == '"' ? strchr("\"\\$`", c) != 0 : !quote && special(c))
			add[out++] = '\\';
		add[out++] = c;
	}
	if (one) {
		strcpy(word + (name - word), first);
		if (!command && stat(word, &st) == 0 && S_ISDIR(st.st_mode))
			add[out++] = '/';
		else {
			if (quote)
				add[out++] = quote;
			add[out++] = ' ';
		}
	}
	add[out] = 0;
	return RL_TAB_ADD;
}
