/* adduser, addgroup, deluser and delgroup: one program with four names. What the parts
 * from BusyBox need is written here again for FUZIX */
#include "libbb.h"
#include <stdarg.h>
#include <dirent.h>

const char *applet_name;
unsigned option_mask32;

static void say(const char *f, va_list ap, int err)
{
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

void bb_perror_msg(const char *f, ...)
{
	int err = errno;
	va_list ap;

	va_start(ap, f);
	say(f, ap, err);
	va_end(ap);
}

void bb_error_msg_and_die(const char *f, ...)
{
	va_list ap;

	va_start(ap, f);
	say(f, ap, 0);
	exit(1);
}

void bb_show_usage(void)
{
	static const char *const usage[] = {
		"adduser [-h home] [-g name] [-s shell] [-G group] [-u number] [-DHS] user\n"
		"       adduser user group",
		"addgroup [-g number] [-S] group\n       addgroup user group",
		"deluser [--remove-home] user",
		"delgroup [user] group"
	};

	fprintf(stderr, "usage: %s\n", usage[(applet_name[0] == 'd') * 2 + (applet_name[3] == 'g')]);
	exit(1);
}

static void *room(size_t n)
{
	void *p = malloc(n);

	if (p == NULL)
		bb_error_msg_and_die("no memory");
	return p;
}

char *xstrdup(const char *s)
{
	return strcpy(room(strlen(s) + 1), s);
}

char *xasprintf(const char *f, ...)
{
	va_list ap;
	char *p;
	int n;

	va_start(ap, f);
	n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	p = room(n + 1);
	va_start(ap, f);
	vsnprintf(p, n + 1, f, ap);
	va_end(ap);
	return p;
}

char *xmalloc_fgetline(FILE *f)
{
	size_t n = 0, size = 0;
	char *s = NULL;
	int c;

	while ((c = getc(f)) != EOF && c != '\n') {
		if (n + 1 >= size && (s = realloc(s, size += 128)) == NULL)
			bb_error_msg_and_die("no memory");
		s[n++] = c;
	}
	if (c == EOF && !n)
		return NULL;
	if (s == NULL)
		s = room(1);
	s[n] = 0;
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

/* Short options by the order in opts, which can start with ^. The long ones are names of
 * short ones: each name, then \1 if it takes a value, then the letter. \xff: only long. */
unsigned getopt32long(char **argv, const char *opts, const char *longopts, ...)
{
	char **value[16], *arg, *s;
	const char *o, *l;
	unsigned mask = 0;
	int i, n = 0, c, wants;
	va_list ap;

	if (*opts == '^')
		opts++;
	va_start(ap, longopts);
	for (o = opts; *o; o++) {
		if (o[1] == ':') {
			value[n] = va_arg(ap, char **);
			o++;
		} else
			value[n] = NULL;
		n++;
	}
	va_end(ap);

	for (i = 1; (arg = argv[i]) != NULL && arg[0] == '-' && arg[1]; i++) {
		if (!strcmp(arg, "--")) {
			i++;
			break;
		}
		s = NULL;
		if (arg[1] == '-') {
			s = strchr(arg, '=');
			if (s)
				*s++ = 0;
			for (l = longopts; *l; l += strlen(l) + 3)
				if (!strcmp(l, arg + 2))
					break;
			if (!*l)
				bb_show_usage();
			wants = l[strlen(l) + 1];
			c = (unsigned char)l[strlen(l) + 2];
			if (!wants && s)
				bb_show_usage();
			if (c == 0xff) {
				mask |= 1;
				continue;
			}
			arg = "";
		} else
			c = (unsigned char)*++arg;
		for (;;) {
			for (o = opts, n = 0; *o && *o != c; o++, n++)
				if (o[1] == ':')
					o++;
			if (!*o || c == ':')
				bb_show_usage();
			mask |= 1U << n;
			if (value[n]) {
				if (!s)
					s = *arg && arg[1] ? arg + 1 : argv[++i];
				if (s == NULL)
					bb_show_usage();
				/* It would end up in the wrong place of the file */
				if (strpbrk(s, ":\n"))
					bb_error_msg_and_die("no : in a value");
				*value[n] = s;
				break;
			}
			if (!*arg || !*++arg)
				break;
			c = (unsigned char)*arg;
		}
	}
	optind = i;
	option_mask32 = mask;
	/* deluser counts its own */
	if (*opts && (!argv[i] || (argv[i + 1] && argv[i + 2])))
		bb_show_usage();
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

	applet_name = p ? p + 1 : argv[0];
	umask(022);
	if (!strcmp(applet_name, "adduser"))
		return adduser_main(argc, argv);
	if (!strcmp(applet_name, "addgroup"))
		return addgroup_main(argc, argv);
	if (!strcmp(applet_name, "deluser") || !strcmp(applet_name, "delgroup"))
		return deluser_main(argc, argv);
	fputs("the name has to be adduser, addgroup, deluser or delgroup\n", stderr);
	return 1;
}
