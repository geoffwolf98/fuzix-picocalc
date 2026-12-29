/* UNIX V7 source code: see /COPYRIGHT or www.tuhs.org for details. */
/* ANSIfied for FUZIX */

/*
 *	test expression
 *	[ expression ]
 */

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#define EQ(a,b)	((tmp=a)==0?0:(strcmp(tmp,b)==0))

#define DIR 1
#define FIL 2
int ap;
int ac;
const char **av;
const char *tmp;

void synbad(const char *s1, const char *s2)
{
	write(2, "test: ", 6);
	write(2, s1, strlen(s1));
	write(2, s2, strlen(s2));
	write(2, "\n", 1);
	exit(2);
}

const char *nxtarg(int mt)
{
	if (ap >= ac) {
		if (mt) {
			ap++;
			return (0);
		}
		synbad("argument expected", "");
	}
	return (av[ap++]);
}

int ftype(const char *f);

int tio(const char *a, int f)
{
	/* FIXME: should use stat and parse permissions */
	f = open(a, f);
	if (f >= 0) {
		close(f);
		return (1);
	}
	return (0);
}

/* A directory cannot be opened for writing, so ask for the rights */
int writable(const char *f)
{
	if (ftype(f) == DIR)
		return access(f, W_OK) == 0;
	return tio(f, 1);
}

/* For root access() always says yes */
int executable(const char *f)
{
	struct stat statb;

	return stat(f, &statb) == 0 && access(f, X_OK) == 0 &&
		(statb.st_mode & 0111);
}

int ftype(const char *f)
{
	struct stat statb;

	if (stat(f, &statb) < 0)
		return (0);
	if ((statb.st_mode & S_IFMT) == S_IFDIR)
		return (DIR);
	return (FIL);
}

int special(const char *f, int type)
{
	struct stat statb;

	return stat(f, &statb) == 0 && (statb.st_mode & S_IFMT) == type;
}

/* Two names of one file */
int same(const char *f, const char *g)
{
	struct stat s, t;

	return stat(f, &s) == 0 && stat(g, &t) == 0 &&
		s.st_dev == t.st_dev && s.st_ino == t.st_ino;
}

int fsizep(const char *f)
{
	struct stat statb;
	if (stat(f, &statb) < 0)
		return (0);
	return (statb.st_size > 0);
}


int e3(void)
{
	int p1;
	register const char *a;
	const char *p2;
	int int1, int2;

	extern int expr(void);

	a = nxtarg(0);
	if (EQ(a, "(")) {
		p1 = expr();
		if (!EQ(nxtarg(0), ")"))
			synbad(") expected", "");
		return (p1);
	}

	if (EQ(a, "-r"))
		return (tio(nxtarg(0), 0));

	if (EQ(a, "-w"))
		return (writable(nxtarg(0)));

	if (EQ(a, "-x"))
		return (executable(nxtarg(0)));

	if (EQ(a, "-e"))
		return (ftype(nxtarg(0)) != 0);

	if (EQ(a, "-d"))
		return (ftype(nxtarg(0)) == DIR);

	if (EQ(a, "-f"))
		return (ftype(nxtarg(0)) == FIL);

	if (EQ(a, "-p"))
		return (special(nxtarg(0), S_IFIFO));

	if (EQ(a, "-b"))
		return (special(nxtarg(0), S_IFBLK));

	if (EQ(a, "-c"))
		return (special(nxtarg(0), S_IFCHR));

	if (EQ(a, "-s"))
		return (fsizep(nxtarg(0)));

	if (EQ(a, "-t")) {
		if (ap >= ac)
			return (isatty(1));
		else
			return (isatty(atoi(nxtarg(0))));
	}

	if (EQ(a, "-n"))
		return (!EQ(nxtarg(0), ""));
	if (EQ(a, "-z"))
		return (EQ(nxtarg(0), ""));

	p2 = nxtarg(1);
	if (p2 == 0)
		return (!EQ(a, ""));
	if (EQ(p2, "-ef"))
		return (same(a, nxtarg(0)));

	if (EQ(p2, "=") || EQ(p2, "=="))
		return (EQ(nxtarg(0), a));

	if (EQ(p2, "!="))
		return (!EQ(nxtarg(0), a));

	if (EQ(a, "-l")) {
		int1 = strlen(p2);
		p2 = nxtarg(0);
	} else {
		int1 = atoi(a);
	}
	int2 = atoi(nxtarg(0));
	if (EQ(p2, "-eq"))
		return (int1 == int2);
	if (EQ(p2, "-ne"))
		return (int1 != int2);
	if (EQ(p2, "-gt"))
		return (int1 > int2);
	if (EQ(p2, "-lt"))
		return (int1 < int2);
	if (EQ(p2, "-ge"))
		return (int1 >= int2);
	if (EQ(p2, "-le"))
		return (int1 <= int2);

	synbad("unknown operator ", p2);
	return -1;
}

int e2(void)
{
	if (EQ(nxtarg(0), "!"))
		return (!e3());
	ap--;
	return (e3());
}

int e1(void)
{
	int p1;

	p1 = e2();
	if (EQ(nxtarg(1), "-a"))
		return (p1 & e1());
	ap--;
	return (p1);
}

int expr(void)
{
	int p1;

	p1 = e1();
	if (EQ(nxtarg(1), "-o"))
		return (p1 | expr());
	ap--;
	return (p1);
}


int main(int argc, const char *argv[])
{

	ac = argc;
	av = argv;
	ap = 1;
	if (EQ(argv[0], "[")) {
		if (!EQ(argv[--ac], "]"))
			synbad("] missing", "");
	}
	argv[ac] = 0;
	if (ac <= 1)
		exit(1);
	/* The number of words comes first: they can be anything, also -f or ! */
	if (ac == 2)
		exit(*argv[1] ? 0 : 1);
	if (ac == 4 && (EQ(argv[2], "=") || EQ(argv[2], "==")))
		exit(strcmp(argv[1], argv[3]) ? 1 : 0);
	if (ac == 4 && EQ(argv[2], "!="))
		exit(strcmp(argv[1], argv[3]) ? 0 : 1);
	ac = expr();
	exit(ac ? 0 : 1);
}
