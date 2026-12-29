#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

ssize_t getdelim(char **line, size_t *size, int end, FILE *f)
{
	size_t n = 0;
	char *p;
	int c;

	if (line == NULL || size == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (*line == NULL)
		*size = 0;
	for (;;) {
		/* Room for one more, and for the 0 */
		if (n + 2 > *size) {
			p = realloc(*line, *size + (*size < 512 ? 128 : 512));
			if (p == NULL) {
				errno = ENOMEM;
				return -1;
			}
			*line = p;
			*size += *size < 512 ? 128 : 512;
		}
		c = getc(f);
		if (c == EOF)
			break;
		(*line)[n++] = c;
		if (c == end)
			break;
	}
	(*line)[n] = 0;
	return n && !ferror(f) ? (ssize_t)n : -1;
}

ssize_t getline(char **line, size_t *size, FILE *f)
{
	return getdelim(line, size, '\n', f);
}
