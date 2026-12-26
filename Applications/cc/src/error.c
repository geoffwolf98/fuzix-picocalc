#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "compiler.h"
#include "symtab.h"

/* Eventually remove stdio usage */

static char buf[20];

static char *uitoa(unsigned int i)
{
	register char *p = buf + sizeof(buf);
	register int c;

	*--p = '\0';
	do {
		c = i % 10;
		i /= 10;
		*--p = '0' + c;
	} while(i);
	return p;
}

unsigned errors;

static void writes(const char *p)
{
	write(2, p, strlen(p));
}

static void writec(const char c)
{
	write(2, &c, 1);
}

static void writeval(unsigned n)
{
	writes(uitoa(n));
}

/* The names are in a file that the pass before this one made */
int names_fd = -1;

static void writename(unsigned id)
{
	struct name n;

	if (lseek(names_fd, 2 + sizeof(n) * (id & 0x7FFF), SEEK_SET) == -1 || read(names_fd, &n, sizeof(n)) != sizeof(n))
		return;
	n.name[NAMELEN - 1] = 0;
	writes(" '");
	writes(n.name);
	writec('\'');
}

static void format_error(unsigned line, const char *kind, const char *p, unsigned c)
{
	writes(filename);
	writec(':');
	writeval(line);
	writes(kind);
	writes(p);
	if (c >= T_SYMBOL)
		writename(c);
	else if (c) {
		writes(" \"");
		writec(c);
		writec('"');
	}
	writec('\n');
}

static void one_error(unsigned line, const char *p, unsigned c)
{
	format_error(line, ": error: ", p, c);
	/* The rest is mostly nonsense that comes from the first ones */
	if (++errors == 20) {
		writes("too many errors\n");
		exit(1);
	}
}

void warning(const char *p)
{
	format_error(line_num, ": warning: ", p, 0);
}

void errorline(unsigned line, const char *p)
{
	one_error(line, p, 0);
}

void error(const char *p)
{
	one_error(line_num, p, 0);
}

void fatal(const char *p)
{
	error(p);
	exit(255);
}

void errorc(const unsigned c, const char *p)
{
	one_error(line_num, p, c);
}

void needlval(void)
{
	error("lvalue required");
}

void badtype(void)
{
	error("bad type");
}


void indirections(void)
{
	error("too many indirections");
}

void typemismatch(void)
{
	error("type mismatch");
}

void invalidtype(void)
{
	error("invalid type");
}

void divzero(void)
{
	warning("division by zero");
}

void notconst(void)
{
	error("must evaluate to a constant");
}
