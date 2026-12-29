/* du - report on disk usage		Author: Alistair G. Crooks */

/*
 *	du.c		1.1	27/5/87		agc	Joypace Ltd.
 *			1.2	24 Mar 89	nick@nswitgould.oz
 *			1.3	31 Mar 89	nick@nswitgould.oz
 *			1.4	22 Feb 90	meulenbr@cst.prl.philips.nl
 *			1.5	09 Jul 91	hp@vmars.tuwien.ac.at
 *			1.6	01 Oct 92	kjb@cs.vu.nl
 *			1.7	04 Jan 93	bde
 *			1.8	19 Sep 94	kjb
 *			1.9	28 Oct 99	kjb
 *
 *	Copyright 1987, Joypace Ltd., London UK. All rights reserved.
 *	This code may be freely distributed, provided that this notice
 *	remains attached.
 *
 *	du - a public domain interpretation of du(1).
 *
 *  1.2: 	Fixed bug involving 14 character long filenames
 *  1.3:	Add [-l levels] option to restrict printing.
 *  1.4:	Added processing of multiple arguments
 *  1.5:	Fixed processing of multiple arguments. General cleanup.
 *  1.6:	Use readdir
 *  1.7:	Merged 1.5 and 1.6.
 *		Print totals even for non-dirs at top level.
 *		Count blocks for each dir before printing total for the dir.
 *		Count blocks for all non-special files.
 *		Don't clutter link buffer with directories.
 *  1.8:	Remember all links.
 *  1.9:	Added -x flag to not cross device boundaries.  Type fixes.
 *
 *		Ported to UZI180 10 Jun 2001 (Hector Peraza)
 *
 *		FUZIX: one path that grows and shrinks with the depth. The
 *		buffer for the names was shared by all levels, so a directory
 *		lost its own name after its first subdirectory. Messages for
 *		what cannot be read, and exit status 1 then.
 *		-x works from the root filesystem, which is device 0.
 */


#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "human.h"

#define	LINELEN		512
#define	NR_ALREADY	512
#define BLOCK_SIZE	512
#define KEEP		4	/* directories held open: 16 files at most */
#define DEEPEST		50	/* levels, for the stack: see Makefile.armm0 */

typedef struct already {
    struct already *al_next;
    int al_dev;
    ino_t al_inum;
    nlink_t al_nlink;
} ALREADY;

int  main(int argc, char *argv[]);
int  done(dev_t dev, ino_t inum, nlink_t nlink);
long dodir(size_t len, int thislev, dev_t dev);

char *prog;			/* program name */
char *optstr = "ahsxdkl:";	/* options */
int  silent = 0;		/* silent mode */
int  all = 0;			/* all directory entries mode */
int  crosschk = 0;		/* do not cross device boundaries mode */
int  people = 0;		/* -h: sizes for people */
int  kbytes = 0;		/* report size in kilobytes, not blocks */
char *startdir = ".";		/* starting from here */
int levels = 20000;		/* # of directory levels to print */
ALREADY *already[NR_ALREADY];
char path[LINELEN];		/* the path we are at */
int errors = 0;			/* exit status */

/*
 *	problem - say why the path could not be read.
 */
static void problem(void)
{
    fprintf(stderr, "%s: %s: %s\n", prog, path, strerror(errno));
    errors = 1;
}

/*
 *	addname - add a directory entry to the path, whose length is len.
 *	Returns the new length, or 0 if it does not fit.
 */
static size_t addname(size_t len, char *f)
{
    size_t n = strlen(f);

    if (len + n + 2 > sizeof(path)) return 0;
    if (len && path[len - 1] != '/') path[len++] = '/';
    strcpy(path + len, f);

    return len + n;
}

/*
 *	done - have we encountered (dev, inum) before? Returns 1 for yes,
 *	0 for no, and remembers (dev, inum, nlink).
 */
int done(dev_t dev, ino_t inum, nlink_t nlink)
{
    register ALREADY **pap, *ap;

    pap = &already[(unsigned) inum % NR_ALREADY];
    while ((ap = *pap) != NULL) {
	if (ap->al_inum == inum && ap->al_dev == dev) {
	    if (--ap->al_nlink == 0) {
		*pap = ap->al_next;
		free(ap);
	    }
	    return 1;
	}
	pap = &ap->al_next;
    }
    if ((ap = malloc(sizeof(*ap))) == NULL) {
	fprintf(stderr, "du: Out of memory\n");
	exit(1);
    }
    ap->al_next = NULL;
    ap->al_inum = inum;
    ap->al_dev = dev;
    ap->al_nlink = nlink - 1;
    *pap = ap;

    return 0;
}

/*
 *	dodir - process the file or directory in path, whose length is
 *	len. Return the long size (in blocks) of it and its descendants.
 */
long dodir(size_t len, int thislev, dev_t dev)
{
    int  maybe_print;
    struct stat s;
    long total;
    DIR  *dir;
    struct dirent *entry;
    size_t newlen;
    off_t at;

    if (lstat(path, &s) < 0) {
	problem();
	return 0L;
    }

    /* Not at the start: 0 is a device too, that of the root filesystem. */
    if (thislev != levels && s.st_dev != dev && crosschk)
	return 0L;

    total = s.st_size;

    if (kbytes)
	total = (total + 1023L) / 1024L;
    else
	total = (total + (long) (BLOCK_SIZE - 1L)) / (long) BLOCK_SIZE;

    switch (s.st_mode & S_IFMT) {
    case S_IFDIR:
        /*
	 * Directories should not be linked except to "." and "..", so this
	 * directory should not already have been done.
	 */
	maybe_print = !silent;
	if (levels - thislev >= DEEPEST) {
	    fprintf(stderr, "%s: %s: too deep\n", prog, path);
	    errors = 1;
	    break;
	}
	if ((dir = opendir(path)) == NULL) {
	    problem();
	    break;
	}
	while ((entry = readdir(dir)) != NULL) {
	    if (strcmp(entry->d_name, ".") == 0 ||
		strcmp(entry->d_name, "..") == 0)
		continue;
	    if ((newlen = addname(len, entry->d_name)) == 0) {
		fprintf(stderr, "%s: %s/%s: name too long\n", prog, path, entry->d_name);
		errors = 1;
		continue;
	    }
	    at = levels - thislev < KEEP ? -1 : telldir(dir);
	    if (at != -1)
		closedir(dir);
	    total += dodir(newlen, thislev - 1, s.st_dev);
	    path[len] = '\0';
	    if (at != -1) {
		if ((dir = opendir(path)) == NULL) {
		    problem();
		    break;
		}
		seekdir(dir, at);
	    }
	}
	if (dir)
	    closedir(dir);
	break;

    case S_IFBLK:
    case S_IFCHR:
	/* st_size for special files is not related to blocks used. */
	total = 0L;
	/* Fall through. */
    default:
	if (s.st_nlink > 1 && done(s.st_dev, s.st_ino, s.st_nlink))
	    return 0L;
	maybe_print = all;
	break;
    }
    if (thislev >= levels || (maybe_print && thislev >= 0))
    {
	if (people)
	    printf("%s\t%s\n", total < 2048 ? human(total * 512, " KMG") :
		human((total + 1) / 2, "KMGT"), path);
	else
	    printf("%ld\t%s\n", total, path);
    }

    return (total);
}

int main(int argc, char *argv[])
{
    int c;

    prog = argv[0];
    while ((c = getopt(argc, argv, optstr)) != EOF)
	switch (c) {
	case 'a':
	    all = 1;
	    break;

	case 'h':
	    people = 1;
	    kbytes = 0;
	    break;

	case 's':
	    silent = 1;
	    break;

	case 'x':
	case 'd':
	    crosschk = 1;
	    break;

	case 'l':
	    levels = atoi(optarg);
	    break;
	    
	case 'k':
	    kbytes = 1;
	    people = 0;
	    break;

	default:
	    fprintf(stderr, "Usage: %s [-ahksx] [-l levels] [startdir]\n", prog);
	    exit(1);
	}

    do {
	if (optind < argc) startdir = argv[optind++];
	if (strlen(startdir) >= sizeof(path)) {
	    fprintf(stderr, "%s: %s: name too long\n", prog, startdir);
	    errors = 1;
	    continue;
	}
	strcpy(path, startdir);
	dodir(strlen(path), levels, 0);
    } while (optind < argc);

    return errors;
}
