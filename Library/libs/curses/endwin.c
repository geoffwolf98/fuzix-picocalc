#include <curses.h>
#include "curspriv.h"
#include <termcap.h>

int endwin(void)
{
	extern char *me, *ve;

	refresh();

	poscur(LINES - 1, 0);

	tputs(me, 1, outc);
	/* It may have been hidden. Not curs_set(1): that makes it very visible */
	if (ve)
		tputs(ve, 1, outc);
	fflush(stdout);

	delwin(stdscr);
	delwin(curscr);
	delwin(_cursvar.tmpwin);

        tcsetattr(1, TCSANOW, &_orig_tty);

	return (OK);
}
