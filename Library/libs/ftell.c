#include <stdio.h>
#include <unistd.h>

long ftell(FILE *fp)
{
   long at;

   /* What was read ahead, or put back with ungetc(), stays there */
   if (!(fp->mode & __MODE_WRITING)) {
      at = lseek(fp->fd, 0L, SEEK_CUR);
      return at < 0 ? at : at - (fp->bufread - fp->bufpos);
   }
   if (fflush(fp) == EOF)
      return EOF;
   return lseek(fp->fd, 0L, SEEK_CUR);
}
