/* The commands from BusyBox: one program with many names. The commands themselves are its
 * source. What they need of its library is written here again, small, for FUZIX */
#include "libbb.h"
#include <stdarg.h>
#include <dirent.h>

const char *applet_name;
unsigned option_mask32;
int logmode = 1, only_names, xfunc_error_retval = 1;
const char bb_msg_standard_input[] = "standard input";

static void say(const char *f, va_list ap, int err)
{
	if (logmode == LOGMODE_NONE)
		return;
	fflush(stdout);
	fprintf(stderr, "%s: ", applet_name);
	vfprintf(stderr, f, ap);
	if (err)
		fprintf(stderr, ": %s", strerror(err));
	fputc('\n', stderr);
}

void bb_error_msg(const char *f, ...)
{
	va_list ap;

	va_start(ap, f);
	say(f, ap, 0);
	va_end(ap);
}

void bb_verror_msg(const char *f, va_list ap, const char *none)
{
	say(f, ap, 0);
}

void bb_perror_msg(const char *f, ...)
{
	int err = errno;
	va_list ap;

	va_start(ap, f);
	say(f, ap, err);
	va_end(ap);
}

void (*die_func)(void);

static void NORETURN die(void)
{
	if (die_func)
		die_func();
	exit(xfunc_error_retval);
}

void bb_error_msg_and_die(const char *f, ...)
{
	va_list ap;

	va_start(ap, f);
	say(f, ap, 0);
	die();
}

void bb_perror_msg_and_die(const char *f, ...)
{
	int err = errno;
	va_list ap;

	va_start(ap, f);
	say(f, ap, err);
	die();
}

static const struct applet {
	const char *name;
	int (*main)(int argc, char **argv);
	const char *usage;
} applets[] = {
#define APPLET(name)
#define NAME(name, main, usage) { name, main##_main, usage },
#include "applets.h"
	{ NULL }
};
static const struct applet *applet;

void bb_show_usage(void)
{
	fprintf(stderr, "usage: %s %s\n", applet_name, applet->usage);
	die();
}

void *xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);

	if (p == NULL)
		bb_error_msg_and_die("no memory");
	return p;
}

char *xstrdup(const char *s)
{
	return strcpy(xmalloc(strlen(s) + 1), s);
}

char *xasprintf(const char *f, ...)
{
	va_list ap;
	char *p;
	int n;

	va_start(ap, f);
	n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	p = xmalloc(n + 1);
	va_start(ap, f);
	vsnprintf(p, n + 1, f, ap);
	va_end(ap);
	return p;
}

/* The line is put together in room that stays, and gets no more than it needs: some keep
 * all the lines of a file. A 0 in it does not end the line, but is the end for others */
char *xmalloc_fgetline(FILE *f)
{
	static char *line;
	static size_t size;
	size_t n = 0;
	int c;

	while ((c = getc(f)) != EOF && c != '\n') {
		if (n == size)
			line = xrealloc(line, size += size < 1024 ? 128 : 1024);
		line[n++] = c;
	}
	return c == EOF && !n ? NULL : xmemdup(line, n);
}

/* n bytes of p, and a 0 */
char *xmemdup(const void *p, size_t n)
{
	char *s = xmalloc(n + 1);

	memcpy(s, p, n);
	s[n] = 0;
	return s;
}

/* With the end of the line, if it has one */
char *xmalloc_fgets(FILE *f)
{
	char *s = xmalloc_fgetline(f);
	size_t n;

	if (s && !feof(f)) {
		n = strlen(s);
		s = xrealloc(s, n + 2);
		strcpy(s + n, "\n");
	}
	return s;
}

unsigned xatou_range(const char *s, unsigned low, unsigned high)
{
	char *end;
	unsigned long n = strtoul(s, &end, 10);

	if (*s < '0' || *s > '9' || *end || n < low || n > high)
		bb_error_msg_and_die("%s: has to be a number from %u to %u", s, low, high);
	return n;
}

char *strchrnul(const char *s, int c)
{
	while (*s && *s != c)
		s++;
	return (char *)s;
}

char *strsep(char **s, const char *delim)
{
	char *p = *s;

	if (p) {
		*s = p + strcspn(p, delim);
		if (**s)
			*(*s)++ = 0;
		else
			*s = NULL;
	}
	return p;
}

char *is_prefixed_with(const char *s, const char *key)
{
	size_t n = strlen(key);

	return strncmp(s, key, n) ? NULL : (char *)s + n;
}

FILE *fopen_or_warn(const char *name, const char *mode)
{
	FILE *f = fopen(name, mode);

	if (f == NULL)
		bb_perror_msg("%s", name);
	return f;
}

struct passwd *xgetpwnam(const char *name)
{
	struct passwd *p = getpwnam(name);

	if (p == NULL)
		bb_error_msg_and_die("unknown user %s", name);
	return p;
}

struct group *xgetgrnam(const char *name)
{
	struct group *g = getgrnam(name);

	if (g == NULL)
		bb_error_msg_and_die("unknown group %s", name);
	return g;
}

const char *get_shell_name(void)
{
	struct passwd *p = getpwuid(0);

	return p && *p->pw_shell ? p->pw_shell : "/bin/sh";
}

/* Short options by the order in opts. ":" takes a value, ":+" a number. "+" in front: end
 * at the first word that is no option. "^" in front: behind the \0 are more rules, with a :
 * between them. -1 ?1 =1 at least, at most, exactly so many other words. "s": -s has to
 * be there. "ta": t also sets a. The long ones are names of
 * short ones: each name, then \0, \1 or \2 for no value, one, or perhaps one, then the
 * letter. From \xf0 on: only long, their bits are after the short ones. "d--u": not both. */
static unsigned options(char **argv, const char *opts, const char *longopts, va_list ap)
{
	void *value[33];	/* mask has 32 bits, and one more for a long option */
	char number[33], *arg, *s, *end;
	const char *o, *l, *rule = NULL;
	unsigned mask = 0;
	int i, n = 0, all, c, k, wants, first = 0, *count, counted = 0;

	if (*opts == '^') {
		opts++;
		rule = opts + strlen(opts) + 1;
	}
	if (*opts == '+') {
		opts++;
		first = 1;
	}
	for (o = opts; *o; o++) {
		value[n] = NULL;
		number[n] = 0;
		if (o[1] == ':') {
			value[n] = va_arg(ap, void *);
			o++;
			if (o[1] == '+' || o[1] == '*' || o[1] == ':') {
				number[n] = *++o;
			}
		}
		n++;
	}
	all = n;
	value[all] = NULL;
	count = NULL;
	for (l = longopts; l && *l; l += strlen(l) + 3)
		if ((unsigned char)l[strlen(l) + 2] == 0xff && l[strlen(l) + 1])
			value[all] = va_arg(ap, void *);
	/* "nn" is a rule: count how often there is a -n */
	for (o = rule; o && *o; o = *end ? end + 1 : end) {
		end = strchrnul(o, ':');
		if (end - o == 2 && isalpha((unsigned char)*o) && o[0] == o[1]) {
			count = va_arg(ap, int *);
			counted = *o;
		}
	}

	/* Options can come after other words too: those go to the end, as getopt() does */
	for (i = 1; (arg = argv[i]) != NULL; i++) {
		if (arg[0] != '-' || !arg[1]) {
			if (first || only_names)
				break;
			for (k = i + 1; argv[k] && (argv[k][0] != '-' || !argv[k][1]); k++);
			if (!argv[k])
				break;
			/* One that needs the next word for its value takes that along */
			s = argv[k];
			wants = 0;
			if (strcmp(s, "--") && s[1] != '-')
				for (end = s + 1; *end; end++) {
					o = strchr(opts, *end);
					if (o && isalnum((unsigned char)*end) && o[1] == ':') {
						wants = !end[1] && o[2] != ':';
						break;
					}
				}
			else if (strcmp(s, "--") && !strchr(s, '='))
				for (l = longopts; l && *l; l += strlen(l) + 3)
					if (!strcmp(l, s + 2))
						wants = l[strlen(l) + 1] == 1;
			wants = wants && argv[k + 1];
			end = argv[k + 1];
			memmove(argv + i + 1 + wants, argv + i, (k - i) * sizeof(*argv));
			argv[i] = s;
			if (wants)
				argv[i + 1] = end;
			arg = s;
		}
		if (!strcmp(arg, "--")) {
			i++;
			break;
		}
		s = NULL;
		if (arg[1] == '-') {
			s = strchr(arg, '=');
			if (s)
				*s++ = 0;
			for (l = longopts; l && *l; l += strlen(l) + 3)
				if (!strcmp(l, arg + 2))
					break;
			if (!l || !*l)
				bb_show_usage();
			wants = l[strlen(l) + 1];
			c = (unsigned char)l[strlen(l) + 2];
			if (!wants && s)
				bb_show_usage();
			if (c >= 0xf0) {
				const char *m;

				for (m = longopts, k = all; m != l; m += strlen(m) + 3)
					if ((unsigned char)m[strlen(m) + 2] >= 0xf0)
						k++;
				mask |= 1U << k;
				if (wants && s && value[all])
					*(char **)value[all] = s;
				continue;
			}
			arg = "";
		} else
			c = (unsigned char)*++arg;
		for (;;) {
			for (o = opts, n = 0; *o && *o != c; o++, n++)
				while (o[1] == ':' || o[1] == '+' || o[1] == '*')
					o++;
			if (!*o || !isalnum(c))
				bb_show_usage();
			/* "a-bc" is a rule: -a undoes a -b or -c before it */
			for (l = rule; l && *l; l = *end ? end + 1 : end) {
				end = strchrnul(l, ':');
				if (*l == c && l[1] == '-' && l[2] != '-')
					for (l += 2; l < end; l++) {
						const char *m;

						for (m = opts, k = 0; *m; m++) {
							if (!isalnum((unsigned char)*m))
								continue;
							if (*m == *l)
								mask &= ~(1U << k);
							k++;
						}
					}
			}
			mask |= 1U << n;
			if (count && c == counted)
				++*count;
			if (value[n]) {
				if (!s && number[n] == ':') {
					/* Only in the same word, as -i.bak */
					if (*arg && arg[1])
						*(char **)value[n] = arg + 1;
					break;
				}
				if (!s)
					s = *arg && arg[1] ? arg + 1 : argv[++i];
				if (s == NULL)
					bb_show_usage();
				/* It would end up in the wrong place of the file */
				if (only_names && strpbrk(s, ":\n"))
					bb_error_msg_and_die("no : in a value");
				if (number[n] == '*')
					llist_add_to_end((llist_t **)value[n], s);
				else if (number[n] == '+')
					*(int *)value[n] = xatoi_range(s, 0, INT_MAX);
				else
					*(char **)value[n] = s;
				break;
			}
			if (!*arg || !*++arg)
				break;
			c = (unsigned char)*arg;
		}
	}
	optind = i;
	for (k = 0; argv[i + k]; k++);
	for (; rule && *rule; rule = *end ? end + 1 : end) {
		end = strchrnul(rule, ':');
		if (*rule == '-' ? k < atoi(rule + 1) : *rule == '?' ? k > atoi(rule + 1) : *rule == '=' ? k != atoi(rule + 1) : 0)
			bb_show_usage();
		if (isalpha((unsigned char)*rule)) {
			for (o = opts, n = 0, c = 0, wants = -1; *o; o++) {
				if (!isalnum((unsigned char)*o))
					continue;
				if (*o == rule[0])
					c = mask >> n & 1;
				if (*o == rule[1])
					wants = n;
				n++;
			}
			if (end - rule == 4 && rule[1] == '-' && rule[2] == '-') {
				for (o = opts, n = 0; *o; o++) {
					if (!isalnum((unsigned char)*o))
						continue;
					if (*o == rule[3] && c && mask >> n & 1)
						bb_show_usage();
					n++;
				}
			}
			if (!c && end - rule == 1)
				bb_show_usage();
			if (c && end - rule == 2 && wants >= 0)
				mask |= 1U << wants;
		}
	}
	option_mask32 = mask;
	return mask;
}

unsigned getopt32long(char **argv, const char *opts, const char *longopts, ...)
{
	va_list ap;
	unsigned mask;

	va_start(ap, longopts);
	mask = options(argv, opts, longopts, ap);
	va_end(ap);
	return mask;
}

unsigned getopt32(char **argv, const char *opts, ...)
{
	va_list ap;
	unsigned mask;

	va_start(ap, opts);
	mask = options(argv, opts, NULL, ap);
	va_end(ap);
	return mask;
}

/* Everything in a folder, and then the folder. Links are not followed */
static int remove_all(const char *path)
{
	struct stat st;
	struct dirent *e;
	DIR *d;
	char *name;
	int bad = 0;

	if (lstat(path, &st)) {
		bb_perror_msg("%s", path);
		return 1;
	}
	if (S_ISDIR(st.st_mode)) {
		d = opendir(path);
		if (d == NULL) {
			bb_perror_msg("%s", path);
			return 1;
		}
		while ((e = readdir(d)) != NULL) {
			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
				continue;
			name = xasprintf("%s/%s", path, e->d_name);
			bad |= remove_all(name);
			free(name);
		}
		closedir(d);
		if (!bad && rmdir(path) == 0)
			return 0;
	} else if (unlink(path) == 0)
		return 0;
	if (!bad)
		bb_perror_msg("%s", path);
	return 1;
}

/* Only a folder that is right in /home: the home of an account can be / as well, or one
 * that others use */
int remove_home(const char *dir)
{
	const char *p = is_prefixed_with(dir, HOME);
	struct stat st;

	if (p == NULL || !*p || *p == '.' || strchr(p, '/')) {
		bb_error_msg("%s is not a folder in /home: it stays", dir);
		return 1;
	}
	if (lstat(dir, &st) || !S_ISDIR(st.st_mode)) {
		bb_error_msg("%s is not a folder: it stays", dir);
		return 1;
	}
	return remove_all(dir);
}

int main(int argc, char *argv[])
{
	char *p = strrchr(argv[0], '/');
	const struct applet *a;

	applet_name = p ? p + 1 : argv[0];
	if (!strcmp(applet_name, "busybox") && argc > 1) {
		argv++;
		argc--;
		applet_name = argv[0];
	}
	for (a = applets; a->name; a++)
		if (!strcmp(applet_name, a->name)) {
			applet = a;
			if (a->main == adduser_main || a->main == addgroup_main || a->main == deluser_main) {
				only_names = 1;
				umask(022);
			}
			return a->main(argc, argv);
		}
	fputs("busybox: these commands are in it:\n", stderr);
	for (a = applets; a->name; a++)
		fprintf(stderr, "%s ", a->name);
	fputc('\n', stderr);
	return 1;
}
