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

/* The next name=value from p on. Returns where to go on, or NULL at the end. */
static const char *next(const char *p, const char *end, const char **name,
	const char **name_end, const char **value, const char **value_end)
{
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
		*name = line;
		*name_end = n;
		*value = eq;
		*value_end = eol;
		return p;
	}
	return NULL;
}

static const char *skip_mark(const char *p, int len)
{
	return len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3) ? p + 3 : p; /* from Windows */
}

int wificonf_parse(const char *text, int len, struct wifi_settings *s)
{
	const char *p = skip_mark(text, len), *end = text + len, *n, *ne, *v, *ve;
	int bad = 0;

	memset(s, 0, sizeof(*s));
	memcpy(s->country, "GB", 3);
	while ((p = next(p, end, &n, &ne, &v, &ve))) {
		if (is_name(n, ne, "ssid"))
			bad |= copy(s->ssid, sizeof(s->ssid), v, ve);
		else if (is_name(n, ne, "password"))
			bad |= copy(s->password, sizeof(s->password), v, ve);
		else if (is_name(n, ne, "country")) {
			if (ve - v != 2)
				bad = -1;
			else {
				s->country[0] = lower(v[0]) - 32;
				s->country[1] = lower(v[1]) - 32;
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

int ftpconf_parse(const char *text, int len, struct ftp_login *f)
{
	const char *p = skip_mark(text, len), *end = text + len, *n, *ne, *v, *ve;
	int bad = 0;

	memset(f, 0, sizeof(*f));
	while ((p = next(p, end, &n, &ne, &v, &ve))) {
		if (is_name(n, ne, "ftp_user"))
			bad |= copy(f->user, sizeof(f->user), v, ve);
		else if (is_name(n, ne, "ftp_password"))
			bad |= copy(f->password, sizeof(f->password), v, ve);
	}
	if (bad || !f->user[0] || !f->password[0]) {
		memset(f, 0, sizeof(*f));
		return -1;
	}
	return 0;
}
