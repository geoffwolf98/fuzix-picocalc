/* The Wi-Fi settings on the card: lines of name=value */
#include <string.h>
#include "wificonf.h"

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int blank(int c)
{
	return c == ' ' || c == '\t' || c == '\r';
}

static int is_name(const char *p, const char *end, const char *name)
{
	while (p < end && *name && lower(*p) == *name)
		p++, name++;
	return p == end && !*name;
}

/* Too long is an error: part of a password is of no use */
static int copy(char *to, int size, const char *p, const char *end)
{
	if (end - p >= size)
		return -1;
	memset(to, 0, size);
	memcpy(to, p, end - p);
	return 0;
}

int wificonf_parse(const char *text, int len, struct wifi_settings *s)
{
	const char *p = text, *end = text + len;
	int bad = 0;

	memset(s, 0, sizeof(*s));
	memcpy(s->country, "GB", 3);
	if (len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3))	/* from Windows */
		p += 3;
	while (p < end && *p) {
		const char *line = p, *eol, *eq, *n;

		while (p < end && *p && *p != '\n')
			p++;
		eol = p;
		if (p < end && *p)
			p++;
		while (line < eol && blank(*line))
			line++;
		while (eol > line && blank(eol[-1]))
			eol--;
		if (line == eol || *line == '#' || *line == ';')
			continue;
		eq = memchr(line, '=', eol - line);
		if (!eq)
			continue;
		for (n = eq; n > line && blank(n[-1]); n--);
		do eq++; while (eq < eol && blank(*eq));
		if (is_name(line, n, "ssid"))
			bad |= copy(s->ssid, sizeof(s->ssid), eq, eol);
		else if (is_name(line, n, "password"))
			bad |= copy(s->password, sizeof(s->password), eq, eol);
		else if (is_name(line, n, "country")) {
			if (eol - eq != 2)
				bad = -1;
			else {
				s->country[0] = lower(eq[0]) - 32;
				s->country[1] = lower(eq[1]) - 32;
			}
		}
	}
	/* WPA wants at least 8 */
	if (bad || !s->ssid[0] || (s->password[0] && strlen(s->password) < 8)) {
		memset(s, 0, sizeof(*s));
		return -1;
	}
	return 0;
}
