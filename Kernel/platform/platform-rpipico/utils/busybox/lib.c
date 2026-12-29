/* More of what the commands from BusyBox need of its library, written again for FUZIX */
#include "libbb.h"

FILE *fopen_or_warn_stdin(const char *name)
{
	if (name == bb_msg_standard_input || !strcmp(name, "-"))
		return stdin;
	return fopen_or_warn(name, "r");
}

int fclose_if_not_stdin(FILE *f)
{
	int bad = ferror(f);

	if (f == stdin)
		clearerr(f);
	else if (fclose(f))
		return -1;
	return bad ? -1 : 0;
}

void fflush_stdout_and_exit(int code)
{
	if (fflush(stdout) || ferror(stdout))
		bb_perror_msg_and_die("can't write");
	exit(code);
}

void *xzalloc(size_t n)
{
	return memset(xmalloc(n), 0, n);
}

void *xrealloc(void *p, size_t n)
{
	p = realloc(p, n);
	if (p == NULL)
		bb_error_msg_and_die("no memory");
	return p;
}

void xwrite(int fd, const void *p, size_t n)
{
	const char *s = p;
	int k;

	while (n) {
		k = write(fd, s, n > 16384 ? 16384 : n);
		if (k == -1 && errno == EINTR)
			continue;
		if (k <= 0)
			bb_perror_msg_and_die("can't write");
		s += k;
		n -= k;
	}
}

/* ---- Numbers ---- */

unsigned long long bb_strtoull(const char *s, char **end, int base)
{
	unsigned long long n;
	char *e;

	/* A sign or blanks are for strtoull(), not for a caller who did not ask */
	errno = 0;
	n = isalnum((unsigned char)*s) ? strtoull(s, &e, base) : (e = (char *)s, 0);
	if (e == s || (*e && !end))
		errno = EINVAL;
	if (end)
		*end = e;
	return n;
}

long long bb_strtoll(const char *s, char **end, int base)
{
	int minus = *s == '-';
	unsigned long long n = bb_strtoull(s + minus, end, base);

	if (errno == 0 && n > (unsigned long long)LLONG_MAX + minus) {
		errno = ERANGE;
		return minus ? LLONG_MIN : LLONG_MAX;
	}
	return minus ? -n : n;
}

int xatoi_range(const char *s, int low, int high)
{
	long long n = bb_strtoll(s, NULL, 10);

	if (errno || n < low || n > high)
		bb_error_msg_and_die("%s: has to be a number from %d to %d", s, low, high);
	return n;
}

const struct suffix_mult kMG_suffixes[] = {
	{ "K", 1024 }, { "k", 1024 }, { "M", 1024 * 1024 }, { "b", 512 }, { "", 0 }
};

static const struct suffix_mult time_units[] = {
	{ "s", 1 }, { "m", 60 }, { "h", 3600 }, { "d", 86400 }, { "", 0 }
};

unsigned long xatoul_sfx(const char *s, const struct suffix_mult *m)
{
	char *end;
	unsigned long long n = bb_strtoull(s, &end, 10);

	/* "" can be in the list too, for a number without a letter */
	if (errno == 0) {
		for (; m->mult && strcmp(m->suffix, end); m++);
		if (!m->mult) {
			if (*end)
				errno = EINVAL;
		} else if (n < 0x80000000UL)
			n *= m->mult;
	}
	if (errno || n > 0x7FFFFFFFUL)
		bb_error_msg_and_die("invalid number '%s'", s);
	return n;
}

unsigned parse_duration_str(char *s)
{
	return xatoul_sfx(s, time_units);
}

/* ---- Lists ---- */

void llist_add_to(llist_t **list, void *data)
{
	llist_t *n = xmalloc(sizeof(*n));

	n->data = data;
	n->link = *list;
	*list = n;
}

void *llist_pop(llist_t **list)
{
	llist_t *n = *list;
	void *data;

	if (n == NULL)
		return NULL;
	data = n->data;
	*list = n->link;
	free(n);
	return data;
}

/* ---- Processes ---- */

int get_signum(const char *name)
{
	static const struct { char name[7]; unsigned char n; } sig[] = {
		{ "HUP", SIGHUP }, { "INT", SIGINT }, { "QUIT", SIGQUIT }, { "KILL", SIGKILL },
		{ "USR1", SIGUSR1 }, { "USR2", SIGUSR2 }, { "ALRM", SIGALRM }, { "TERM", SIGTERM },
		{ "STOP", SIGSTOP }, { "CONT", SIGCONT }
	};
	unsigned i = bb_strtoull(name, NULL, 10);

	if (errno == 0)
		return i < 32 ? (int)i : -1;
	if (!strncmp(name, "SIG", 3))
		name += 3;
	for (i = 0; i < sizeof(sig) / sizeof(*sig); i++)
		if (!strcmp(name, sig[i].name))
			return sig[i].n;
	return -1;
}

pid_t xfork(void)
{
	pid_t pid;

	fflush(NULL);
	pid = fork();
	if (pid < 0)
		bb_perror_msg_and_die("fork");
	return pid;
}

/* Go on as a process of its own, that nobody waits for */
void daemonize(void)
{
	if (xfork())
		_exit(0);
	setsid();
}

void BB_EXECVP_or_die(char **argv)
{
	int err;

	execvp(argv[0], argv);
	err = errno;
	bb_perror_msg("can't execute '%s'", argv[0]);
	exit(err == ENOENT ? 127 : 126);
}

int bb_nice(void)
{
#ifdef ON_PC
	return nice(0);
#else
	return nice(0) - 20;	/* the kernel never gives less than 0 */
#endif
}

int bb_setpriority(int prio)
{
	int by = prio - bb_nice();

	errno = 0;
	return nice(by) == -1 && errno ? -1 : 0;
}

/* ---- Names ---- */

char *concat_path_file(const char *path, const char *name)
{
	while (*name == '/')
		name++;
	return xasprintf("%s%s%s", path, last_char_is(path, '/') ? "" : "/", name);
}

char *xmalloc_readlink(const char *name)
{
	char *s = xmalloc(513);
	int n = readlink(name, s, 512);

	if (n < 0) {
		free(s);
		return NULL;
	}
	s[n] = 0;
	return s;
}

char *xmalloc_readlink_or_warn(const char *name)
{
	char *s = xmalloc_readlink(name);

	if (s == NULL)
		bb_perror_msg("%s", name);
	return s;
}

/* From / down, with no link in it. The last part does not have to be there */
char *xmalloc_realpath_coreutils(const char *name)
{
	char *done, *todo, *p, *s, *t;
	struct stat st;
	int links = 0, n;

	if (!*name) {
		errno = ENOENT;
		return NULL;
	}
	done = xmalloc(1024);
	*done = 0;
	if (*name != '/' && (getcwd(done, 1024) == NULL || !strcmp(done, "/")))
		*done = 0;
	for (todo = p = xstrdup(name); *p; ) {
		while (*p == '/')
			p++;
		n = strcspn(p, "/");
		if (n == 0)
			break;
		s = p;
		p += n;
		if (n == 1 && *s == '.')
			continue;
		if (n == 2 && s[0] == '.' && s[1] == '.') {
			t = strrchr(done, '/');
			if (t)
				*t = 0;
			continue;
		}
		t = done;
		done = xasprintf("%s/%.*s", t, n, s);
		if (lstat(done, &st)) {
			free(t);
			if (errno == ENOENT && !p[strspn(p, "/")])
				break;
			goto bad;
		}
		if (S_ISLNK(st.st_mode)) {
			s = xmalloc_readlink(done);
			free(done);
			done = t;
			if (s == NULL || ++links > 16) {
				if (s)
					errno = EMLINK;
				goto bad;
			}
			if (*s == '/')
				*done = 0;
			t = todo;
			todo = xasprintf("%s%s", s, p);
			free(s);
			free(t);
			p = todo;
			continue;
		}
		free(t);
		if (!S_ISDIR(st.st_mode) && *p) {
			errno = ENOTDIR;
			goto bad;
		}
	}
	free(todo);
	if (!*done)
		return strcpy(done, "/");
	return done;
bad:
	free(todo);
	free(done);
	return NULL;
}

int realpath_main(int argc, char **argv)
{
	char *s;
	int bad = 0;

	getopt32(argv, "^" "" "\0" "-1");
	for (argv += optind; *argv; argv++) {
		s = xmalloc_realpath_coreutils(*argv);
		if (s)
			puts(s);
		else {
			bb_perror_msg("%s", *argv);
			bad = 1;
		}
		free(s);
	}
	fflush_stdout_and_exit(bad);
}

/* Other letters and digits for the X at the end, until there is nothing of that name */
static char *new_name(char *name, int folder)
{
	static const char set[] = "abcdefghijklmnopqrstuvwxyz0123456789";
	size_t n = strlen(name), i;
	unsigned long r = time(NULL) * 31UL + getpid() * 7919UL;
	struct stat st;
	int t;

	if (n < 6 || strcmp(name + n - 6, "XXXXXX")) {
		errno = EINVAL;
		return NULL;
	}
	for (t = 0; t < 100; t++) {
		for (i = n - 6; i < n; i++) {
			r = r * 1103515245UL + 12345;
			name[i] = set[(r >> 16) % 36];
		}
		if (folder ? mkdir(name, 0700) == 0 : lstat(name, &st) && errno == ENOENT)
			return name;
		if (folder && errno != EEXIST)
			return NULL;
	}
	return NULL;
}

char *mktemp(char *name)
{
	if (new_name(name, 0) == NULL)
		*name = 0;
	return name;
}

char *mkdtemp(char *name)
{
	return new_name(name, 1);
}

char *skip_whitespace(const char *s)
{
	return (char *)s + strspn(s, " \t\n\v\f\r");
}

char *skip_non_whitespace(const char *s)
{
	return (char *)s + strcspn(s, " \t\n\v\f\r");
}

long long llabs(long long n)
{
	return n < 0 ? -n : n;
}
