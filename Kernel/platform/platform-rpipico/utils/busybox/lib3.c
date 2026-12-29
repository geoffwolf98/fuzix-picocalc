/* What grep, sed, find and diff from BusyBox need of its library, written again for FUZIX */
#include "libbb.h"
#include <regex.h>

const char bb_msg_requires_arg[] = "%s requires an argument";
const char bb_msg_invalid_arg_to[] = "invalid argument '%s' to '%s'";

/* ---- Lists and text ---- */

void llist_add_to_end(llist_t **list, void *data)
{
	while (*list)
		list = &(*list)->link;
	*list = xzalloc(sizeof(llist_t));
	(*list)->data = data;
}

void llist_free(llist_t *n, void (*freeit)(void *data))
{
	while (n) {
		void *data = llist_pop(&n);

		if (freeit)
			freeit(data);
	}
}

unsigned count_strstr(const char *s, const char *sub)
{
	size_t len = strlen(sub);
	unsigned n = 0;

	if (len == 0)
		return strlen(s) + 1;
	for (; (s = strstr(s, sub)) != NULL; s += len)
		n++;
	return n;
}

char *xmalloc_substitute_string(const char *s, int count, const char *sub, const char *by)
{
	size_t len = strlen(sub), bylen = strlen(by);
	char *buf = xmalloc(strlen(s) + count * ((int)bylen - (int)len) + 1), *d = buf;
	const char *end;

	for (; (end = strstr(s, sub)) != NULL; s = end + len) {
		memcpy(d, s, end - s);
		d += end - s;
		memcpy(d, by, bylen);
		d += bylen;
	}
	strcpy(d, s);
	return buf;
}

const char *bb_basename(const char *name)
{
	const char *p = strrchr(name, '/');

	return p ? p + 1 : name;
}

void xregcomp(regex_t *re, const char *s, int flags)
{
	char msg[60];
	int err = regcomp(re, s, flags);

	if (err) {
		regerror(err, re, msg, sizeof(msg));
		bb_error_msg_and_die("bad regex '%s': %s", s, msg);
	}
}

/* strings are one after the other, "" is the last */
int index_in_strings(const char *s, const char *key)
{
	int i;

	for (i = 0; *s; s += strlen(s) + 1, i++)
		if (strcmp(s, key) == 0)
			return i;
	return -1;
}

static int by_text(const void *a, const void *b)
{
	return strcmp(*(char **)a, *(char **)b);
}

void qsort_string_vector(char **v, unsigned n)
{
	qsort(v, n, sizeof(*v), by_text);
}

unsigned isqrt(unsigned long n)
{
	unsigned r = 0, bit;

	for (bit = 1U << 15; bit; bit >>= 1)
		if ((unsigned long)(r + bit) * (r + bit) <= n)
			r += bit;
	return r;
}

/* ---- Files ---- */

void xstat(const char *name, struct stat *st)
{
	if (stat(name, st))
		bb_perror_msg_and_die("can't stat '%s'", name);
}

off_t xlseek(int fd, off_t where, int from)
{
	off_t r = lseek(fd, where, from);

	if (r == (off_t)-1)
		bb_perror_msg_and_die("lseek");
	return r;
}

FILE *xfopen_for_write(const char *name)
{
	FILE *f = fopen(name, "w");

	if (f == NULL)
		bb_perror_msg_and_die("can't open '%s'", name);
	return f;
}

/* Up to a new line or a 0 byte, with it. *end is the length */
char *bb_get_chunk_from_file(FILE *f, size_t *end)
{
	size_t n = 0, room = 0;
	char *line = NULL;
	int c;

	while ((c = getc(f)) != EOF) {
		if (n + 1 >= room)
			line = xrealloc(line, room = room ? room * 2 : 80);
		line[n++] = c;
		if (c == 0 || (end && c == '\n'))
			break;
	}
	if (end)
		*end = n;
	if (line)
		line[n] = 0;
	return line;
}

int spawn_and_wait(char **argv)
{
	int pid, st;

	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		execvp(argv[0], argv);
		st = errno;
		bb_perror_msg("can't execute '%s'", argv[0]);
		_exit(st == ENOENT ? 127 : 126);
	}
	if (pid == -1 || waitpid(pid, &st, 0) != pid) {
		bb_perror_msg("%s", argv[0]);
		return -1;
	}
	return WIFEXITED(st) ? WEXITSTATUS(st) : WTERMSIG(st) + 0x180;
}

/* ---- All of a tree ---- */

/* BusyBox reads a directory while it is in those below it, and has all of them open. A
 * program has 16 files here, so the names are read first and it is closed again. */
#define DEEPEST 50

static char *names_in(const char *dir, unsigned *len)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char *names = NULL;
	unsigned n = 0, room = 0, l;

	if (d == NULL)
		return NULL;
	names = xmalloc(room = 128);
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2])))
			continue;
		l = strlen(e->d_name) + 1;
		if (n + l > room)
			names = xrealloc(names, room *= 2);
		memcpy(names + n, e->d_name, l);
		n += l;
	}
	closedir(d);
	*len = n;
	return names;
}

static NOINLINE int all_in(recursive_state_t *state, const char *name);

static int one(recursive_state_t *state, const char *name)
{
	struct stat st;
	int r;

	/* For FUZIX "" is the current directory, and what is in it would be in / */
	if (!*name)
		errno = ENOENT;
	if (!*name || stat(name, &st)) {
		if (!(state->flags & ACTION_QUIET))
			bb_perror_msg("%s", name);
		return FALSE;
	}
	if (!S_ISDIR(st.st_mode))
		return state->fileAction ? state->fileAction(state, name, &st) : TRUE;
	if (!(state->flags & ACTION_RECURSE))
		return state->dirAction ? state->dirAction(state, name, &st) : TRUE;
	if (!(state->flags & ACTION_DEPTHFIRST) && state->dirAction) {
		r = state->dirAction(state, name, &st);
		if (r == SKIP)
			return TRUE;
		if (r == FALSE)
			return FALSE;
	}
	r = all_in(state, name);
	if ((state->flags & ACTION_DEPTHFIRST) && state->dirAction &&
	    !state->dirAction(state, name, &st))
		r = FALSE;
	return r;
}

static NOINLINE int all_in(recursive_state_t *state, const char *name)
{
	unsigned len, i;
	char *names, *path;
	int r = TRUE;

	if (state->depth >= DEEPEST) {
		bb_error_msg("%s: more than %d levels", name, DEEPEST);
		return FALSE;
	}
	names = names_in(name, &len);
	if (names == NULL) {
		if (!(state->flags & ACTION_QUIET))
			bb_perror_msg("%s", name);
		return FALSE;
	}
	state->depth++;
	for (i = 0; i < len; i += strlen(names + i) + 1) {
		path = concat_path_file(name, names + i);
		if (one(state, path) == FALSE)
			r = FALSE;
		free(path);
	}
	state->depth--;
	free(names);
	return r;
}

int recursive_action(const char *name, unsigned flags,
	int (*file)(struct recursive_state *, const char *, struct stat *),
	int (*dir)(struct recursive_state *, const char *, struct stat *), void *data)
{
	recursive_state_t state;

	state.flags = flags;
	state.depth = 0;
	state.userData = data;
	state.fileAction = file;
	state.dirAction = dir;
	return one(&state, name);
}
