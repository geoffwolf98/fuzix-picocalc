#include "stdio-l.h"

int fputc(int ch, FILE * fp)
{
	register int v;

	v = fp->mode;
	/* If last op was a read ... */
	if ((v & __MODE_READING) && fflush(fp))
		return EOF;
	/* Can't write or there's been an error then return EOF. Writing after
	   reading up to the end of the file is fine */
	if ((v & (__MODE_WRITE | __MODE_ERR)) != __MODE_WRITE)
		return EOF;
	/* Buffer is full */
	if (fp->bufpos >= fp->bufend && fflush(fp))
		return EOF;
	/* Right! Do it! */
	*(fp->bufpos++) = ch;
	fp->mode |= __MODE_WRITING;

	/* Unbuffered or Line buffered and end of line */
	if (((ch == '\n' && (v & _IOLBF)) || (v & _IONBF)) && fflush(fp))
		return EOF;
	/* Can the macro handle this by itself ? */
	if (v & (__MODE_IOTRAN | _IOLBF | _IONBF))
		fp->bufwrite = fp->bufstart;	/* Nope */
	else
		fp->bufwrite = fp->bufend;	/* Yup */
	/* Correct return val */
	return (unsigned char) ch;
}
