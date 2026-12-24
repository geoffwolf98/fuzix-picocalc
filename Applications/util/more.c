/*
 * Copyright (c) 1993 by David I. Bell
 * Permission is granted to use, distribute, or modify this source,
 * provided that this copyright notice remains intact.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/ioctl.h>

int more(FILE *fp);

static int rows = 24, cols = 80;

int main(int argc, char *argv[])
{
    FILE *fp;
    char *name;
    int  next;

#ifdef TIOCGWINSZ
    struct winsize w;

    if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > 2 && w.ws_col > 8) {
        rows = w.ws_row;
        cols = w.ws_col;
    }
#endif
    if (argc == 1) {

        next = dup(0);
        close(0);
        name = getenv("CTTY");
        if (!name) {
            fprintf(stderr, "%s: CTTY not set\n", argv[0]);
            return -1;
        }
        if (open(name, O_RDWR) == 0) {
	    fp = fdopen(next, "r");
            if (fp) more(fp);
        } else {
	    perror("more (CTTY)");
	}

    } else while (argc-- > 1) {

	name = *(++argv);

	fp = fopen(name, "r");
	if (fp == NULL) {
	    perror(name);
	    return 1;
	}
	
	printf("<< %s >>\n", name);
	next = more(fp);
	fclose(fp);
	if (!next) break;
    }
    
    return 0;
}

int more(FILE *fp)
{
    int  ch, line, col;
    char buf[80];

    line = 1;
    col = 0;

    while ((ch = fgetc(fp)) != EOF) {
	switch (ch) {
	case '\r':
	    col = 0;
	    break;

	case '\n':
	    line++;
	    col = 0;
	    break;

	case '\t':
	    col = ((col + 1) | 0x07) + 1;
	    break;

	case '\b':
	    if (col > 0) --col;
	    break;

	default:
	    col++;
	}

	putchar(ch);
	if (col >= cols) {
	    col -= cols;
	    ++line;
	}
	if (line < rows)
	    continue;

	if (col > 0)
	    putchar('\n');

	printf("--More--");
	    fflush(stdout);

	if (read(0, buf, sizeof(buf)) < 0) {
	    return 0;
	}
	ch = buf[0];
	if (ch == ':')
	    ch = buf[1];

	switch (ch) {
	case 'N':	/* next file */
	case 'n':
	    return 1;

	case 'Q':	/* quit */
	case 'q':
	    return 0;
	}

	col = 0;
	line = 1;
    }

    return 1;
}
