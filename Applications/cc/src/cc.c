/*
 *	cc: runs the parts of the C compiler, each one in its own process and
 *	so with all of the memory.
 *
 *	cc [-c] [-E] [-o out] [-I dir] [-D name[=value]] [-U name] [-L dir]
 *	   [-l lib] [-v] file.c ... file.o ... lib.a ...
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>

#ifndef CCDIR
#define CCDIR	"/usr/lib/cc"
#endif
#ifndef INCDIR
#define INCDIR	"/usr/include"
#endif
#ifndef LIBDIR
#define LIBDIR	"/usr/lib"
#endif

#define MAX	64

static const char *cpp[MAX] = { CCDIR "/cpp", "-D__STDC__=1", "-D__FCC__", "-D__ARM_EABI__", "-D__FUZIX__",
	NULL };
static const char *ld[MAX] = { CCDIR "/ld" };
static const char *libs[MAX];
static const char *mine[MAX];		/* objects that go away again */
static unsigned ncpp = 5, nld = 1, nlibs, nmine;
static unsigned verbose, failed;
static char temp[4][32];

static void bad(const char *a, const char *b)
{
	fprintf(stderr, "cc: %s %s\n", a, b);
	exit(1);
}

static void add(const char **to, unsigned *n, const char *s)
{
	if (*n == MAX - 4)
		bad("too many options:", s);
	to[(*n)++] = s;
	to[*n] = NULL;
}

/* Stops and cleans up what is not complete */
static void clean(int sig)
{
	unsigned i;

	for (i = 0; i < 4; i++)
		if (temp[i][0])
			unlink(temp[i]);
	for (i = 0; i < nmine; i++)
		unlink(mine[i]);
	if (sig)
		_exit(1);
}

static int run(const char **arg, const char *in, const char *out)
{
	int status, fd;
	pid_t pid;
	unsigned i;

	if (verbose) {
		for (i = 0; arg[i]; i++)
			fprintf(stderr, "%s ", arg[i]);
		fprintf(stderr, "%s%s %s%s\n", in ? "< " : "", in ? in : "", out ? "> " : "", out ? out : "");
	}
	pid = fork();
	if (pid == -1) {
		perror("cc: fork");
		return 1;
	}
	if (pid == 0) {
		if (in) {
			fd = open(in, O_RDONLY);
			if (fd == -1 || dup2(fd, 0) == -1) {
				perror(in);
				_exit(1);
			}
			close(fd);
		}
		if (out) {
			fd = open(out, O_RDWR | O_CREAT | O_TRUNC, 0666);
			if (fd == -1 || dup2(fd, 1) == -1) {
				perror(out);
				_exit(1);
			}
			close(fd);
		}
		execv(arg[0], (char **) arg);
		perror(arg[0]);
		_exit(1);
	}
	while (waitpid(pid, &status, 0) != pid) {
		if (errno != EINTR) {
			perror("cc: wait");
			return 1;
		}
	}
	if (status & 0x7F)
		fprintf(stderr, "cc: %s was stopped by signal %d\n", arg[0], status & 0x7F);
	return status;
}

static int compile(const char *in, const char *out, unsigned only_cpp)
{
	const char *arg[4];
	unsigned n = ncpp;

	add(cpp, &n, "-I" INCDIR);
	add(cpp, &n, in);
	if (only_cpp)
		return run(cpp, NULL, NULL);
	if (run(cpp, NULL, temp[0]))
		return 1;
	arg[0] = CCDIR "/cc0";
	arg[1] = temp[1];		/* the names */
	arg[2] = NULL;
	if (run(arg, temp[0], temp[2]))
		return 1;
	arg[0] = CCDIR "/cc1";
	arg[1] = temp[1];
	arg[2] = NULL;
	if (run(arg, temp[2], temp[0]))
		return 1;
	arg[0] = CCDIR "/cc2";
	arg[1] = temp[1];
	arg[2] = NULL;
	return run(arg, temp[0], out);
}

static char *copy(const char *s, unsigned extra)
{
	char *p = malloc(strlen(s) + extra + 1);

	if (p == NULL)
		bad("no", "memory");
	return strcpy(p, s);
}

int main(int argc, char *argv[])
{
	const char *out = NULL, *a, *files[MAX];
	unsigned nfiles = 0, only_object = 0, only_cpp = 0, i, k;
	char *o, *p;

	for (i = 1; i < argc; i++) {
		a = argv[i];
		if (a[0] != '-') {
			add(files, &nfiles, a);
			continue;
		}
		switch (a[1]) {
		case 'c':
			only_object = 1;
			break;
		case 'E':
			only_cpp = 1;
			break;
		case 'v':
			verbose = 1;
			break;
		case 'O':	/* there is only one way that it does things */
		case 'g':
		case 'W':
		case 's':
			break;
		case 'o':
			if (a[2])
				out = a + 2;
			else if (++i < argc)
				out = argv[i];
			break;
		case 'z':	/* as others have it: -z stack-size=20480 */
			o = (char *) (a[2] ? a + 2 : ++i < argc ? argv[i] : "");
			k = strncmp(o, "stack-size=", 11) ? 0 : strtoul(o + 11, &p, 0);
			if (k < 1024 || k > 262144 || *p)
				bad("not -z stack-size=1024 to 262144:", o);
			o = copy("-z", 12);
			sprintf(o + 2, "%u", (k + 1023) & ~1023);
			add(ld, &nld, o);
			break;
		case 'I':
		case 'D':
		case 'U':
		case 'L':
		case 'l':
			/* "-I dir" is the same as "-Idir" */
			if (!a[2]) {
				if (++i >= argc)
					bad("nothing after", a);
				o = copy(a, strlen(argv[i]));
				strcat(o, argv[i]);
				a = o;
			}
			if (a[1] == 'l')
				add(libs, &nlibs, a);
			else if (a[1] == 'L')
				add(ld, &nld, a);
			else
				add(cpp, &ncpp, a);
			break;
		default:
			bad("unknown option", a);
		}
	}
	if (nfiles == 0) {
		fprintf(stderr, "usage: cc [-c] [-o out] [-I dir] [-D name[=value]] [-L dir] [-l lib] [-z stack-size=N] file.c ...\n");
		return 1;
	}
	if (only_object && out && nfiles > 1)
		bad("one -o for several files:", out);
	for (i = 0; i < 4; i++)
		sprintf(temp[i], "/tmp/cc%u.%u", (unsigned) getpid(), i);
	signal(SIGINT, clean);
	signal(SIGTERM, clean);
	add(ld, &nld, "-L" LIBDIR);
	add(ld, &nld, LIBDIR "/crt0.o");
	for (i = 0; i < nfiles; i++) {
		a = files[i];
		k = strlen(a);
		if (k < 3 || strcmp(a + k - 2, ".c")) {
			add(ld, &nld, a);
			continue;
		}
		if (nfiles > 1 && !only_cpp)
			printf("%s:\n", a);
		fflush(stdout);
		/* dir/x.c becomes x.o here */
		p = strrchr(a, '/');
		o = copy(p ? p + 1 : a, 0);
		o[strlen(o) - 1] = 'o';
		if (only_object && out)
			o = (char *) out;
		else if (!only_object && nfiles == 1)
			o = temp[3];
		else if (!only_object)
			add(mine, &nmine, o);
		if (compile(a, o, only_cpp)) {
			unlink(o);
			failed = 1;
			if (!only_object)
				break;
		}
		add(ld, &nld, o);
	}
	if (!only_cpp && !only_object && !failed) {
		add(ld, &nld, "-o");
		add(ld, &nld, out ? out : "a.out");
		for (i = 0; i < nlibs; i++)
			add(ld, &nld, libs[i]);
		add(ld, &nld, "-lc");
		add(ld, &nld, "-lgcc");
		failed = run(ld, NULL, NULL) != 0;
	}
	clean(0);
	return failed;
}
