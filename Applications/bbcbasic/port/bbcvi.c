/* *VI for BBC BASIC on FUZIX: the program as text into vi, and back.
   What is in memory stays until all of the text has been looked at.
   Written for the PicoCalc, under the licence of BBC BASIC, see LICENSE */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "BBC.h"

extern FILE *vitext, *exchan, *spchan ;
void error (int, const char *) ;
void text (const char *) ;
void crlf (void) ;
void SystemIO (int) ;
void clear (void) ;
void listline (signed char *, int *) ;
char *lexan (char *, char *, unsigned char) ;
int vitest (const char *) ;	// VITEST: tests/basic has no other programs to run

#ifdef VITEST
#define VITMP ""
#else
#define VITMP "/tmp/"
#endif
#define VILINE 2000	// longer than any line that fits in a program
#define VIROOM (4 * VILINE + 16) // for one, and what becomes of it: "GOTO 1,1,1" gets longer

static int run_vi (const char *name)
{
	char cmd[40] ;
	int r ;
	sprintf (cmd, "vi %s", name) ;
#ifdef VITEST
	return vitest (name) ;
#endif
	SystemIO (1) ;
	r = system (cmd) ;
	SystemIO (0) ;
	return r ;
}

static unsigned int visum (FILE *f)
{
	unsigned int sum = 1 ;
	int c ;
	rewind (f) ;
	while ((c = getc (f)) != EOF)
		sum = (sum ^ c) * 16777619 + 1 ;
	return sum ;
}

// One line to text, with CR and NUL. Returns its length, -1: the end, -2: too long
static int viline (FILE *f, char *line)
{
	int c, n = 0 ;
	while (((c = getc (f)) != EOF) && (c != '\n'))
		if (c != '\r')
		    {
			if (n >= VILINE)
				return -2 ;
			line[n++] = c ;
		    }
	line[n] = 0x0D ;
	line[n + 1] = 0 ;
	return (n || (c != EOF)) ? n : -1 ;
}

// Reads the text, for real if 'to' is not NULL. Returns 0, or the line that is wrong
static int viread (FILE *f, unsigned char *to, unsigned char *top, char *line, int numbered, const char **why)
{
	unsigned int size = 0, room = top - (unsigned char *) (vpage + zero) ;
	int n, where = 0 ;
	char *p, *out = line + VILINE + 8 ;
	unsigned int number ;

	rewind (f) ;
	while ((n = viline (f, line)) != -1)
	    {
		where++ ;
		*why = "is too long" ;
		if (n == -2)
			return where ;
		for (p = line, number = 0; (*p >= '0') && (*p <= '9') && (number <= 65535); p++)
			number = number * 10 + *p - '0' ;
		if (number > 65535)
		    {
			*why = "has a number above 65535" ;
			return where ;
		    }
		// The number has blanks before it
		while ((*p == ' ') || (*p == '\t')) p++ ;
		if ((number == 0) && (*p >= '0') && (*p <= '9'))
		    {
			for (; (*p >= '0') && (*p <= '9') && (number <= 65535); p++)
				number = number * 10 + *p - '0' ;
			if (number > 65535)
			    {
				*why = "has a number above 65535" ;
				return where ;
			    }
			while ((*p == ' ') || (*p == '\t')) p++ ;
		    }
		if (numbered && (number == 0) && (*p == 0x0D))
			continue ;	// an empty line between those with numbers
		n = lexan (p, out, 1) - out + 3 ;
		if (n > 255)
			return where ;
		size += n ;
		if (size + 4 > room)
		    {
			*why = "is where the memory is full" ;
			return where ;
		    }
		if (to)
		    {
			to[0] = n ;
			to[1] = number ;
			to[2] = number >> 8 ;
			memcpy (to + 3, out, n - 3) ;
			to += n ;
		    }
	    }
	*why = "can not be read" ;
	if (ferror (f))
		return where + 1 ;
	if (to)
	    {
		to[0] = 0 ;
		to[1] = to[2] = 0xFF ;
	    }
	return 0 ;
}

// New lines without a number get one that fits. Returns 0 if they are not in order then
static int vinumber (unsigned char *p)
{
	unsigned int last = 0, next, step ;
	unsigned char *q ;
	int n, ok = 1 ;

	for (; *p; p += *p)
	    {
		next = p[1] + 256 * p[2] ;
		if (next == 0)
		    {
			for (n = 1, q = p; *q && !(next = q[1] + 256 * q[2]); q += *q) n++ ;
			step = *q ? (next > last ? (next - last) / n : 0) : 10 ;
			if (step > 10) step = 10 ;
			next = last + step ;
			if ((step == 0) || (next > 65535))
			    {
				ok = 0 ;
				continue ;
			    }
			p[1] = next ;
			p[2] = next >> 8 ;
		    }
		if (next <= last)
			ok = 0 ;
		last = next ;
	    }
	return ok ;
}

void edit_vi (void)
{
	static char name[24] ;
	unsigned char *prog = (unsigned char *) (vpage + zero), *p, *top ;
	unsigned int sum ;
	int fd, i, n, bad, numbered = *prog, status ; // so it stays if all lines have a number
	unsigned char save[4] ;
	const char *why ;
	char *line ;
	int empty = !*prog ;

	p = (unsigned char *) (curlin + zero) ;
	if ((p < (unsigned char *) buff) || (p >= (unsigned char *) buff + 256))
		error (254, "Not in a program") ;
	if (exchan || spchan)
		error (254, "Not with *EXEC or *SPOOL") ;
	for (p = prog; *p; p += *p)
	    {
		if (*p < 4)
			error (254, "Not a program that can be listed") ;
		if ((p[1] | p[2]) == 0)
			numbered = 0 ;
	    }

	for (i = 0, fd = -1; (fd < 0) && (i < 26); i++)
	    {
		sprintf (name, VITMP "bbc%d%c.bas", getpid (), 'a' + i) ;
		fd = open (name, O_RDWR | O_CREAT | O_EXCL, 0600) ;
	    }
	vitext = (fd < 0) ? NULL : fdopen (fd, "w+") ;
	if (vitext == NULL)
	    {
		if (fd >= 0) close (fd) ;
		error (189, "Couldn't create file") ;
	    }

	// As LIST has it, but not cut at the width of the screen
	save[0] = lstopt ; save[1] = vwidth ;
	lstopt = 3 ; vwidth = 0 ;
	for (p = prog, n = 0; *p; p += *p)
	    {
		listline ((signed char *) p + 1, &n) ;
		putc ('\n', vitext) ;
	    }
	lstopt = save[0] ; vwidth = save[1] ;
	bad = fflush (vitext) || ferror (vitext) ;
	sum = visum (vitext) ;
	if (fclose (vitext))
		bad = 1 ;
	vitext = NULL ;
	if (bad)
	    {
		unlink (name) ;
		error (189, "Couldn't write to file") ;
	    }

	status = run_vi (name) ;

	{
		FILE *f = fopen (name, "r") ;
		if (f == NULL)
			error (214, "File or path not found") ;
		if (visum (f) == sum)
		    {
			fclose (f) ;
			unlink (name) ;
			if (status)
				error (254, "vi did not start") ;
			return ;	// nothing changed, the variables are still there
		    }

		// All of it at the end of the memory first, line by line
		clear () ;
		top = (unsigned char *) (himem + zero) - 1024 ;	// not esp: a register, others use it
		line = (char *) (((size_t) top - VIROOM) & ~3) ;
		why = "is where the memory is full" ;
		bad = 1 ;
		if (line > (char *) prog + 4 && line > (char *) (pfree + zero))
		    {
			top = (unsigned char *) line ;
			if (empty)	// then the first line of the text says it
			    {
				rewind (f) ;
				while ((n = viline (f, line)) == 0) ;
				for (p = (unsigned char *) line; (*p == ' ') || (*p == '\t'); p++) ;
				numbered = (n > 0) && (*p >= '0') && (*p <= '9') ;
			    }
			bad = viread (f, NULL, top, line, numbered, &why) ;
			if (bad == 0)
				bad = viread (f, prog, top, line, numbered, &why) ;
		    }
		fclose (f) ;
	}
	if (bad)
	    {
		sprintf (accs, "Line %d of the text\r\n%s.\r\nThe program is as before, the text is\r\nin %s", bad, why, name) ;
		text (accs) ;
		crlf () ;
		error (256, NULL) ;
	    }
	unlink (name) ;
	if (numbered && !vinumber (prog))
	    {
		text ("Line numbers not in order: RENUMBER") ;
		crlf () ;
	    }
	clear () ;
	error (256, NULL) ;	// to the prompt: what was to come is gone
}
