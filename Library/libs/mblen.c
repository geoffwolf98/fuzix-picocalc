/* Every character is one byte here */
#include <stdlib.h>

int mbtowc(wchar_t *to, const char *s, size_t n)
{
	if (s == NULL)
		return 0;
	if (n == 0)
		return -1;
	if (to)
		*to = (unsigned char)*s;
	return *s != 0;
}

int mblen(const char *s, size_t n)
{
	return mbtowc(NULL, s, n);
}

int wctomb(char *to, wchar_t c)
{
	if (to == NULL)
		return 0;
	if ((unsigned long)c > 255)
		return -1;
	*to = c;
	return 1;
}

size_t mbstowcs(wchar_t *to, const char *s, size_t n)
{
	size_t i;

	for (i = 0; to == NULL || i < n; i++) {
		if (to)
			to[i] = (unsigned char)s[i];
		if (s[i] == 0)
			break;
	}
	return i;
}

size_t wcstombs(char *to, const wchar_t *s, size_t n)
{
	size_t i;

	for (i = 0; to == NULL || i < n; i++) {
		if ((unsigned long)s[i] > 255)
			return (size_t)-1;
		if (to)
			to[i] = s[i];
		if (s[i] == 0)
			break;
	}
	return i;
}
