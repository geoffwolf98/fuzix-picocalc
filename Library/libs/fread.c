/* stdio.c
 * Copyright (C) 1996 Robert de Bath <rdebath@cix.compulink.co.uk>
 * This file is part of the Linux-8086 C library and is distributed
 * under the GNU Library General Public License.
 */

/* This is an implementation of the C standard IO package. */

#include "stdio-l.h"

/*
 * fread will often be used to read in large chunks of data calling read()
 * directly can be a big win in this case.
 */
int fread(void *buf, size_t size, size_t nelm, FILE * fp)
{
	register int len, v;
	unsigned bytes, got = 0;

	if (!buf || !size || !nelm || !fp)
		return 0;
	v = fp->mode;
	/* Want to do this to bring the file pointer up to date */
	if (v & __MODE_WRITING)
		fflush(fp);
	/* Can't read or there's been an EOF or error then return zero */
	if ((v & (__MODE_READ | __MODE_EOF | __MODE_ERR)) != __MODE_READ)
		return 0;
	/* This could be long, doesn't seem much point tho */
	bytes = size * nelm;
	len = fp->bufread - fp->bufpos;
	if (len >= bytes) {	/* Enough buffered */
		memcpy(buf, fp->bufpos, bytes);
		fp->bufpos += bytes;
		return nelm;
	} else if (len > 0) {	/* Some buffered */
		memcpy(buf, fp->bufpos, len);
		got = len;
		fp->bufpos += len;
	}
	/* Need more; do it with a direct read. What is in the buffer is then no
	   longer what is just before the place in the file, see fseek() */
	fp->bufpos = fp->bufread = fp->bufstart;
	/* A pipe gives less at a time than asked for, that is not the end of it */
	do {
		len = read(fp->fd, (char *) buf + got, bytes - got);
		if (len < 0) {
			fp->mode |= __MODE_ERR;
			break;
		}
		if (len == 0) {
			fp->mode |= __MODE_EOF;
			break;
		}
		got += len;
	} while (got < bytes);
	return got / size;
}
