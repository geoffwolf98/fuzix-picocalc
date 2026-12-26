/* initscr.c - initialize the curses library */

#include <stdio.h>
#include <stdlib.h>
#include <curses.h>
#include "curspriv.h"

WINDOW *initscr(void)
{
	char *term;

	/* Hardly any program looks at the result, so stop here, as others do */
	if ((term = getenv("TERM")) == NULL || setterm(term) == ERR) {
		fputs("Error opening terminal: ", stderr);
		fputs(term ? term : "TERM is not set", stderr);
		fputs(".\n", stderr);
		exit(1);
	}
	gettmode();
	if ((_cursvar.tmpwin = newwin(LINES, COLS, 0, 0)) == (WINDOW *)ERR)
		return NULL;
	if ((curscr = newwin(LINES, COLS, 0, 0)) == (WINDOW *)ERR) 
		return NULL;
	if ((stdscr = newwin(LINES, COLS, 0, 0)) == (WINDOW *)ERR)
		return NULL;
	clearok(curscr, TRUE);
	return(stdscr);
}
