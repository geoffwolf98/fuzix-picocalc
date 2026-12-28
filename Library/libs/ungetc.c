#include <stdio.h>
#include <string.h>
#include <unistd.h>

int ungetc(int c, FILE *fp)
{
   if (c == EOF)
      return EOF;
   if (fp->mode & __MODE_WRITING)
      fflush(fp);

   /* Can't read or there's been an error then return EOF */
   if ((fp->mode & (__MODE_READ | __MODE_ERR)) != __MODE_READ)
      return EOF;

   if (fp->bufpos == fp->bufstart) {
      /* Make room, there is some unless a whole buffer was just read */
      if (fp->bufread >= fp->bufend)
	 return EOF;
      memmove(fp->bufpos + 1, fp->bufpos, fp->bufread - fp->bufpos);
      fp->bufpos++;
      fp->bufread++;
   }
   /* Can't do fast fseeks. There is something to read again after the end */
   fp->mode |= __MODE_UNGOT | __MODE_READING;
   fp->mode &= ~__MODE_EOF;
   return *--fp->bufpos = (unsigned char) c;
}
