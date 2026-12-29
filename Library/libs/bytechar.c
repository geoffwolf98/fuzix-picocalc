/* See bytechar.h */
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include "bytechar.h"

int byte_get(int *c, const char *s, size_t n)
{
	if (n == 0)
		return -1;
	*c = (unsigned char) *s;
	return *c != 0;
}

int byte_ctype(const char *name)
{
	static const char names[] =
		"alnum\0alpha\0blank\0cntrl\0digit\0graph\0lower\0print\0punct\0space\0upper\0xdigit\0";
	const char *p;
	int i = 1;

	for (p = names; *p; p += strlen(p) + 1, i++)
		if (strcmp(p, name) == 0)
			return i;
	return 0;
}

int byte_isctype(int c, int class)
{
	if (c < 0 || c > 127)
		return 0;
	switch (class) {
	case 1: return isalnum(c) != 0;
	case 2: return isalpha(c) != 0;
	case 3: return c == ' ' || c == '\t';
	case 4: return iscntrl(c) != 0;
	case 5: return isdigit(c) != 0;
	case 6: return c > ' ' && c < 127;
	case 7: return islower(c) != 0;
	case 8: return c >= ' ' && c < 127;
	case 9: return ispunct(c) != 0;
	case 10: return isspace(c) != 0;
	case 11: return isupper(c) != 0;
	case 12: return isxdigit(c) != 0;
	}
	return 0;
}

int byte_tolower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

int byte_toupper(int c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}
