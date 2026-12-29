/*
 * wget and curl: get a page or a file from the web. One program with two names, and
 * those of their options that are of use here. All of it is our own.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "tls.h"
#ifdef ON_PC
#include <netdb.h>
#define NAME_MAX_HERE 30
#else
#include "../netd/netdb.h"
#define siginterrupt(s, f)
#define NAME_MAX_HERE 30
#endif

#ifndef TIMEOUT
#define TIMEOUT 30		/* seconds without a sign of life */
#define PAUSE 2			/* before trying again */
#endif
#define TRIES 5
#define HOPS 10
#define LINE 1024

/* How it ends, as curl does. wget has numbers of its own */
#define E_UNSUPPORTED 1
#define E_USAGE 2
#define E_URL 3
#define E_HOST 6
#define E_CONNECT 7
#define E_CUT 18
#define E_STATUS 22
#define E_WRITE 23
#define E_TIME 28
#define E_HOPS 47
#define E_REPLY 52
#define E_TLS 35
#define E_TRUST 60

struct url {
	char host[128];
	uint16_t port;
	uint8_t tls;
	char login[96];			/* name:password, if it is in the address */
	char path[LINE];
};

static struct url at;
static int wget;
static int quiet, show_errors, follow, head, with_headers, fail, resume;
static const char *out_name;		/* NULL: the standard output */
static const char *method, *agent, *login;
static const char *extra[16];
static int extras;
static char *post;
static size_t post_size;

static int sock = -1;
static char buf[2048];
static int have, used;
static char line[LINE], where[LINE], reason[64];
static int out = 1;
static uint32_t offset;			/* what is in the file already */
static uint32_t total;			/* of the whole file, if known */
static int total_known;
static volatile int timed_out;

static void complain(const char *a, const char *b)
{
	if (quiet && !show_errors)
		return;
	fflush(stdout);
	fprintf(stderr, "%s: %s%s%s\n", wget ? "wget" : "curl", a, *b ? ": " : "", b);
}

static int finish(int code)
{
	if (wget && code)
		code = code == E_STATUS ? 8 : code == E_TLS || code == E_TRUST ? 5 : code == E_USAGE ? 2 : code == E_WRITE ? 3 :
			code == E_URL || code == E_UNSUPPORTED ? 1 : 4;
	return code;
}

static void on_alarm(int s)
{
	timed_out = 1;
	signal(SIGALRM, on_alarm);
}

static int is(const char *a, const char *b)
{
	return strcasecmp(a, b) == 0;
}

/* ---- the address ---- */

static int hex(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

/* Take out ./ and ../ */
static void clean_path(char *p)
{
	char *q = strchr(p, '?'), *from = p, *to = p, *end = q ? q : p + strlen(p), *n;
	size_t l;

	while (from < end) {
		for (n = from + 1; n < end && *n != '/'; n++)
			;
		l = n - from;
		if (l == 2 && from[1] == '.') {
			if (n == end)
				*to++ = '/';
		} else if (l == 3 && from[1] == '.' && from[2] == '.') {
			while (to > p && *--to != '/')
				;
			if (n == end)
				*to++ = '/';
		} else {
			memmove(to, from, l);
			to += l;
		}
		from = n;
	}
	if (to == p)
		*to++ = '/';
	memmove(to, end, strlen(end) + 1);
}

/* Nothing odd may get into the request */
static int set_path(struct url *u, const char *s)
{
	char *p = u->path, *end = u->path + sizeof(u->path) - 4;

	if (*s != '/')
		*p++ = '/';
	for (; *s && *s != '#'; s++) {
		if (p >= end)
			return -1;
		if ((unsigned char)*s <= ' ' || *s == 127 || *s == '"' || *s == '<' || *s == '>')
			p += sprintf(p, "%%%02X", (unsigned char)*s);
		else
			*p++ = *s;
	}
	*p = 0;
	clean_path(u->path);
	return 0;
}

static int parse(struct url *u, const char *s)
{
	const char *p = strstr(s, "://"), *end, *a;
	unsigned long port = 80;
	int tls = 0;
	size_t l;

	if (p && p < s + strcspn(s, "/?#")) {
		if (!strncasecmp(s, "https://", 8)) {
			port = 443;
			tls = 1;
		} else if (strncasecmp(s, "http://", 7)) {
			complain("only http:// and https:// work", s);
			return E_UNSUPPORTED;
		}
		s = p + 3;
	}
	end = s + strcspn(s, "/?#");
	u->login[0] = 0;
	for (a = end; a > s; a--)
		if (a[-1] == '@') {
			l = a - 1 - s;
			if (l >= sizeof(u->login))
				goto bad;
			memcpy(u->login, s, l);
			u->login[l] = 0;
			s = a;
			break;
		}
	l = strcspn(s, ":/?#");
	if (l == 0 || l >= sizeof(u->host))
		goto bad;
	memcpy(u->host, s, l);
	u->host[l] = 0;
	if (strspn(u->host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_") != l)
		goto bad;
	s += l;
	if (*s == ':' && s + 1 < end) {
		char *e;
		if (s[1] < '0' || s[1] > '9')
			goto bad;
		port = strtoul(s + 1, &e, 10);
		if (e != end || port == 0 || port > 65535)
			goto bad;
	}
	u->port = port;
	u->tls = tls;
	if (set_path(u, end) == 0)
		return 0;
bad:
	complain("this is no address of a page", s);
	return E_URL;
}

/* Where a redirection goes. Without a host it is the same one */
static int parse_next(const char *s)
{
	static struct url n;
	static char t[LINE * 2];
	char *p;
	size_t l = strcspn(s, ":/?#");
	int r;

	if (s[l] == ':' || (s[0] == '/' && s[1] == '/')) {
		if (s[l] != ':') {
			strcpy(t, at.tls ? "https:" : "http:");
			strcat(t, s);
			s = t;
		}
		r = parse(&n, s);
		if (r)
			return r;
		if (strcasecmp(n.host, at.host) || n.port != at.port || at.tls > n.tls) {
			/* A password is not for others */
			int i, k;
			login = NULL;
			for (i = k = 0; i < extras; i++)
				if (strncasecmp(extra[i], "authorization:", 14) && strncasecmp(extra[i], "cookie:", 7) &&
				    strncasecmp(extra[i], "host:", 5))
					extra[k++] = extra[i];
			extras = k;
		} else if (!n.login[0])
			strcpy(n.login, at.login);
		at = n;
		return 0;
	}
	strcpy(t, at.path);
	p = strchr(t, '?');
	if (p)
		*p = 0;
	if (s[0] == '/')
		t[0] = 0;
	else if (s[0] != '?' && s[0] != '#' && s[0])
		strrchr(t, '/')[1] = 0;
	strcat(t, s);
	if (set_path(&at, t)) {
		complain("too long", "address");
		return E_URL;
	}
	return 0;
}

/* The name for the file is the last part of the address */
static char *name_from(const struct url *u)
{
	static char name[LINE];
	const char *s, *end = u->path + strcspn(u->path, "?");
	char *p = name, *dot;
	int l;

	for (s = end; s[-1] != '/'; s--)
		;
	while (s < end) {
		int c = *s++;
		if (c == '%' && hex(s[0]) >= 0 && hex(s[1]) >= 0) {
			c = hex(s[0]) << 4 | hex(s[1]);
			s += 2;
		}
		if ((unsigned char)c < ' ' || c == 127 || c == '/')
			c = '_';
		*p++ = c;
	}
	*p = 0;
	if (!strcmp(name, "") || !strcmp(name, ".") || !strcmp(name, ".."))
		return strcpy(name, "index.html");
	/* A name can only be so long here. Keep the end, that says what it is */
	l = strlen(name);
	if (l > NAME_MAX_HERE - 3) {
		dot = strrchr(name, '.');
		if (!dot || dot == name || strlen(dot) > 8)
			dot = name + l;
		memmove(name + NAME_MAX_HERE - 3 - strlen(dot), dot, strlen(dot) + 1);
	}
	return name;
}

/* wget does not write over a file that is there */
static char *unused_name(char *name)
{
	struct stat st;
	size_t l = strlen(name);
	int i;

	for (i = 1; i < 100 && stat(name, &st) == 0; i++)
		sprintf(name + l, ".%d", i);
	return name;
}

/* ---- the connection ---- */

static void hang_up(void)
{
	if (sock != -1)
		close(sock);
	sock = -1;
}

static int dial(void)
{
	struct sockaddr_in sin;
	struct hostent *h;
	int i;

	have = used = 0;
	errno = 0;
	h = gethostbyname(at.host);
	if (!h && errno == ENETDOWN) {
		complain("no network, see wifi. Cannot reach", at.host);
		return E_HOST;
	}
	if (!h || !h->h_addr_list[0]) {
		complain("cannot find the address of", at.host);
		return E_HOST;
	}
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(at.port);
	signal(SIGALRM, on_alarm);
	siginterrupt(SIGALRM, 1);
	for (i = 0; h->h_addr_list[i]; i++) {
		memcpy(&sin.sin_addr, h->h_addr_list[i], 4);
		sock = socket(AF_INET, SOCK_STREAM, 0);
		if (sock == -1) {
			if (errno == ENETDOWN) {
				complain("no network, see wifi. Cannot reach", at.host);
				return E_CONNECT;
			}
			break;
		}
		timed_out = 0;
		alarm(TIMEOUT);
		if (connect(sock, (struct sockaddr *)&sin, sizeof(sin)) == 0) {
			alarm(0);
			return 0;
		}
		alarm(0);
		hang_up();
	}
	complain(timed_out ? "no answer from" : "cannot connect to", at.host);
	return timed_out ? E_TIME : E_CONNECT;
}

/* The socket itself, also for tls.c */
int net_read(void *none, unsigned char *p, size_t l)
{
	int n;

	alarm(TIMEOUT);
	n = read(sock, p, l);
	alarm(0);
	return n > 0 ? n : at.tls ? -1 : n;
}

int net_write(void *none, const unsigned char *p, size_t l)
{
	int n;

	alarm(TIMEOUT);
	n = write(sock, p, l > 1024 ? 1024 : l);
	alarm(0);
	return n > 0 ? n : -1;
}

static int greet(void)
{
	const char *e;

	timed_out = 0;
	if (tls_open(at.host) == 0)
		return 0;
	e = tls_error();
	complain(timed_out ? "no answer from" : e ? e : "the connection broke", at.host);
	return timed_out ? E_TIME : tls_distrust() ? E_TRUST : E_TLS;
}

static int send_all(const char *p, size_t l)
{
	int n;

	if (at.tls)
		return l && tls_write(p, l) < 0 ? -1 : 0;
	while (l) {
		n = net_write(NULL, (const unsigned char *)p, l);
		if (n < 0)
			return -1;
		p += n;
		l -= n;
	}
	return 0;
}

/* More into buf. 0 at the end, -1 for an error */
static int more(void)
{
	timed_out = 0;
	have = at.tls ? tls_read(buf, sizeof(buf)) : net_read(NULL, (unsigned char *)buf, sizeof(buf));
	used = 0;
	if (have < 0) {
		have = 0;
		return -1;
	}
	return have;
}

static int next_char(void)
{
	if (used == have && more() <= 0)
		return -1;
	return (unsigned char)buf[used++];
}

/* A line without its end. -1 if there is none, -2 if it is too long */
static int next_line(void)
{
	int c, n = 0, r = 0;
	unsigned long all = 0;

	while ((c = next_char()) != '\n') {
		if (c == -1 || ++all > 65536)
			return -1;
		if (n < LINE - 1)
			line[n++] = c;
		else
			r = -2;
	}
	if (n && line[n - 1] == '\r')
		n--;
	line[n] = 0;
	return r ? r : n;
}

/* ---- the request ---- */

static char req[1024];
static size_t req_used;
static int req_bad;

static void put(const char *s, size_t l)
{
	size_t n;

	while (l) {
		if (req_used == sizeof(req)) {
			req_bad |= send_all(req, req_used);
			req_used = 0;
		}
		n = sizeof(req) - req_used;
		if (n > l)
			n = l;
		memcpy(req + req_used, s, n);
		req_used += n;
		s += n;
		l -= n;
	}
}

static void puts_(const char *s)
{
	put(s, strlen(s));
}

static void put_field(const char *name, const char *value)
{
	puts_(name);
	puts_(": ");
	puts_(value);
	puts_("\r\n");
}

static void put_login(const char *s)
{
	static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t l = strlen(s);
	uint32_t v;
	char q[4];

	puts_("Authorization: Basic ");
	while (l) {
		size_t n = l > 3 ? 3 : l;
		v = (uint32_t)(unsigned char)s[0] << 16;
		if (n > 1)
			v |= (unsigned char)s[1] << 8;
		if (n > 2)
			v |= (unsigned char)s[2];
		q[0] = set[v >> 18];
		q[1] = set[v >> 12 & 63];
		q[2] = n > 1 ? set[v >> 6 & 63] : '=';
		q[3] = n > 2 ? set[v & 63] : '=';
		put(q, 4);
		s += n;
		l -= n;
	}
	puts_("\r\n");
}

static int given(const char *name)
{
	size_t l = strlen(name);
	int i;

	for (i = 0; i < extras; i++)
		if (!strncasecmp(extra[i], name, l) && extra[i][l] == ':')
			return 1;
	return 0;
}

static int ask(void)
{
	char n[32];
	int i;

	req_used = req_bad = 0;
	puts_(method ? method : head ? "HEAD" : post ? "POST" : "GET");
	puts_(" ");
	puts_(at.path);
	puts_(" HTTP/1.1\r\n");
	if (!given("host")) {
		puts_("Host: ");
		puts_(at.host);
		if (at.port != (at.tls ? 443 : 80)) {
			sprintf(n, ":%u", at.port);
			puts_(n);
		}
		puts_("\r\n");
	}
	if (!given("user-agent"))
		put_field("User-Agent", agent ? agent : wget ? "Wget/1.0 (FUZIX)" : "curl/1.0 (FUZIX)");
	if (!given("accept"))
		put_field("Accept", "*/*");
	if (login || at.login[0])
		put_login(login ? login : at.login);
	if (offset) {
		sprintf(n, "bytes=%lu-", (unsigned long)offset);
		put_field("Range", n);
	}
	if (post) {
		if (!given("content-type"))
			put_field("Content-Type", "application/x-www-form-urlencoded");
		sprintf(n, "%lu", (unsigned long)post_size);
		put_field("Content-Length", n);
	}
	for (i = 0; i < extras; i++) {
		puts_(extra[i]);
		puts_("\r\n");
	}
	put_field("Connection", "close");
	puts_("\r\n");
	if (post)
		put(post, post_size);
	/* It may have said no and gone before all was sent: the answer tells */
	req_bad |= send_all(req, req_used);
	if (at.tls)
		req_bad |= tls_flush();
	return 0;
}

/* ---- the answer ---- */

static int code;
static int chunked, length_known, where_bad;
static uint32_t length;			/* of what comes now */
static uint32_t range_start, range_total;
static int range_ok, range_total_known;

static int write_all(const char *p, size_t l)
{
	int n;

	while (l) {
		n = write(out, p, l);
		if (n <= 0) {
			if (errno != EPIPE)
				complain("cannot write", strerror(errno));
			return E_WRITE;
		}
		p += n;
		l -= n;
	}
	return 0;
}

static int number(const char *s, uint32_t *v)
{
	char *e;

	if (*s < '0' || *s > '9')
		return 0;
	errno = 0;
	*v = strtoul(s, &e, 10);
	return errno == 0;
}

static int headers(void)
{
	char *v, *s;
	int n, count;

	do {
		n = next_line();
		if (n < 0 || strncmp(line, "HTTP/", 5) || !(s = strchr(line, ' '))) {
			complain(timed_out ? "no answer from" : "no page in the answer of", at.host);
			return timed_out ? E_TIME : E_REPLY;
		}
		code = atoi(s + 1);
		if (code < 100 || code > 999) {
			complain("no page in the answer of", at.host);
			return E_REPLY;
		}
		while (*s == ' ')
			s++;
		for (n = 0; s[n] && n < (int)sizeof(reason) - 1; n++)
			reason[n] = (unsigned char)s[n] < ' ' || (unsigned char)s[n] > 126 ? '?' : s[n];
		reason[n] = 0;
		chunked = length_known = range_ok = range_total_known = where_bad = 0;
		where[0] = 0;
		for (count = 0; ; count++) {
			if ((head || with_headers) && !wget) {
				if ((n = write_all(line, strlen(line))) || (n = write_all("\r\n", 2)))
					return n;
			} else if (head && !quiet)
				fprintf(stderr, "  %s\n", line);
			if (count && !line[0])
				break;
			n = next_line();
			if (n == -1 || count > 200) {
				complain("the answer was cut off", at.host);
				return timed_out ? E_TIME : E_CUT;
			}
			v = strchr(line, ':');
			if (!v)
				continue;
			*v = 0;
			for (s = v + 1; *s == ' ' || *s == '\t'; s++)
				;
			if (is(line, "content-length"))
				length_known = number(s, &length);
			else if (is(line, "transfer-encoding"))
				chunked = strcasestr(s, "chunked") != NULL;
			else if (is(line, "location")) {
				strcpy(where, s);
				where_bad = n == -2;
			} else if (is(line, "content-range") && !strncasecmp(s, "bytes ", 6)) {
				s += 6;
				range_ok = number(s, &range_start);
				if ((s = strchr(s, '/')))
					range_total_known = number(s + 1, &range_total);
			}
			*v = ':';
		}
	} while (code < 200);
	return 0;
}

static time_t began, shown;
static uint32_t got;

static void progress(int end)
{
	time_t now;
	uint32_t s, all = offset + got;

	if (quiet || out == 1 || !(isatty(2) || (end && wget)))
		return;
	time(&now);
	if (!end && now == shown)
		return;
	shown = now;
	s = now - began;
	fprintf(stderr, "%s%6luK", isatty(2) ? "\r" : "", (unsigned long)(all / 1024));
	if (total_known && total)
		fprintf(stderr, " of %luK %3d%%", (unsigned long)(total / 1024),
			(int)(total > 40000000 ? all / (total / 100) : all * 100 / total));
	fprintf(stderr, " %5luK/s ", (unsigned long)(got / 1024 / (s ? s : 1)));
	if (end)
		fputs("\n", stderr);
}

/* So much, or all there is if it is not known. 0, E_CUT, E_TIME or E_WRITE */
static int copy(int known, uint32_t left)
{
	int n;

	while (!known || left) {
		if (used == have) {
			n = more();
			if (n < 0)
				return timed_out ? E_TIME : E_CUT;
			if (n == 0)
				return known ? E_CUT : 0;
		}
		n = have - used;
		if (known && (uint32_t)n > left)
			n = left;
		if (write_all(buf + used, n))
			return E_WRITE;
		used += n;
		left -= n;
		got += n;
		progress(0);
	}
	return 0;
}

static int body(void)
{
	uint32_t size;
	int r, i, d;

	if (!chunked)
		return copy(length_known, length);
	for (;;) {
		if (next_line() == -1)
			return timed_out ? E_TIME : E_CUT;
		size = 0;
		for (i = 0; (d = hex(line[i])) >= 0; i++) {
			if (size >> 28)
				return E_CUT;
			size = size << 4 | d;
		}
		if (i == 0)
			return E_CUT;
		if (size == 0)
			break;
		if ((r = copy(1, size)))
			return r;
		if (next_line() != 0)
			return E_CUT;
	}
	/* What may follow is of no use here */
	while (next_line() > 0)
		;
	return 0;
}

static int open_out(void)
{
	if (!out_name || (offset && out != 1))
		return 0;
	if (out != 1)
		close(out);
	out = open(out_name, O_WRONLY | O_CREAT | (offset ? 0 : O_TRUNC), 0666);
	if (out == -1) {
		complain(out_name, strerror(errno));
		out = 1;
		return E_WRITE;
	}
	if (lseek(out, offset, SEEK_SET) == -1)
		return E_WRITE;
	return 0;
}

/* From the request to the end of the page. Follows where it is sent */
static int get(void)
{
	int r, hops = 0;

	for (;;) {
		if (wget && !quiet)
			fprintf(stderr, "http%s://%s%s\n", at.tls ? "s" : "", at.host, at.path);
		if ((r = dial()) || (at.tls && (r = greet())))
			return r;
		ask();
		if ((r = headers()))
			return r;
		if (code < 300 || code > 308 || code == 304 || code == 300 || !where[0] || !follow)
			break;
		hang_up();
		if (where_bad) {
			complain("too long", "address");
			return E_URL;
		}
		if (++hops > HOPS) {
			complain("sent on too often", at.host);
			return E_HOPS;
		}
		if (code < 304 && post && !method) {
			free(post);
			post = NULL;
		}
		if ((r = parse_next(where)))
			return r;
	}
	if (offset && code == 416 && (!range_total_known || range_total == offset)) {
		if (!quiet)
			fprintf(stderr, "%s is complete already\n", out_name);
		return 0;
	}
	if (code >= 400 && (wget || fail)) {
		complain("the server says", reason);
		return E_STATUS;
	}
	if (head || code == 204 || code == 304)
		return 0;
	if (offset && code == 206 && (!range_ok || range_start != offset ||
	    (total_known && range_total_known && range_total != total))) {
		complain("cannot go on where it stopped", out_name);
		return E_REPLY;
	}
	if (offset && code != 206) {
		if (code >= 300) {
			complain("the server says", reason);
			return E_STATUS;
		}
		if (!quiet)
			fputs("The server only sends it all: from the start\n", stderr);
		offset = 0;
	}
	if ((r = open_out()))
		return r;
	total_known = 0;
	if (code == 206 && range_total_known) {
		total = range_total;
		total_known = 1;
	} else if (length_known && !chunked) {
		total = offset + length;
		total_known = 1;
	}
	got = 0;
	time(&began);
	shown = began;
	r = body();
	progress(1);
	if (r == E_CUT || r == E_TIME)
		complain(r == E_TIME ? "nothing more came" : "the connection broke", at.host);
	return r;
}

static void usage(void)
{
	fputs(wget ?
"usage: wget [-q] [-c] [-O FILE] ADDRESS\n"
" -O  the name for the file, - for the screen\n"
" -c  go on with one that broke off\n"
" -q  say nothing\n"
" -S  show what the server says about it\n" :
"usage: curl [options] ADDRESS\n"
" -o FILE  write to it     -O  with its own name\n"
" -L  follow redirections  -C -  go on with a file\n"
" -I  only the headers     -i  with the headers\n"
" -d DATA or @FILE  send   -H 'NAME: VALUE'\n"
" -u NAME:PASSWORD         -A AGENT  -X METHOD\n"
" -s  say nothing  -S  but errors  -f  no error pages\n", stderr);
	exit(2);
}

static void add_post(const char *s)
{
	size_t l = strlen(s), room;
	char *n;
	int fd = -1, r;

	if (*s == '@') {
		fd = strcmp(s, "@-") ? open(s + 1, O_RDONLY) : 0;
		if (fd == -1) {
			complain(s + 1, strerror(errno));
			exit(finish(26));
		}
		l = 0;
	}
	room = post_size + 1 + l + (fd == -1 ? 0 : 1024);
	n = realloc(post, room);
	if (!n)
		goto full;
	if (post)
		n[post_size++] = '&';
	post = n;
	if (fd == -1) {
		memcpy(post + post_size, s, l);
		post_size += l;
		return;
	}
	while ((r = read(fd, post + post_size, room - post_size)) > 0) {
		post_size += r;
		if (post_size == room) {
			n = realloc(post, room += 1024);
			if (!n)
				goto full;
			post = n;
		}
	}
	if (fd)
		close(fd);
	return;
full:
	complain("not enough memory", "");
	exit(finish(27));
}

int main(int argc, char *argv[])
{
#ifdef STACK_TEST
	extern void stack_mark(void);
	stack_mark();
#endif
	const char *p = strrchr(argv[0], '/'), *address = NULL, *v;
	int i, own_name = 0, r, tries = 0;
	struct stat st;

	p = p ? p + 1 : argv[0];
	wget = strncmp(p, "curl", 4) != 0;
	follow = wget;
	own_name = wget;
	signal(SIGPIPE, SIG_IGN);
	for (i = 1; i < argc; i++) {
		p = argv[i];
		if (p[0] != '-' || !p[1]) {
			if (address)
				usage();
			address = p;
			continue;
		}
		if (p[1] == '-')
			usage();
		while (*++p) {
			if (strchr(wget ? "O" : "odHuAXC", *p)) {
				/* Its value is the rest, or the next */
				v = p[1] ? p + 1 : argv[++i];
				if (!v)
					usage();
				if (strpbrk(v, "\r\n") && *p != 'd') {
					complain("no line ends in", "options");
					return 2;
				}
				switch (*p) {
				case 'O':
				case 'o':
					own_name = 0;
					out_name = strcmp(v, "-") ? v : NULL;
					break;
				case 'd': add_post(v); break;
				case 'H':
					if (extras == 16 || !strchr(v, ':'))
						usage();
					extra[extras++] = v;
					break;
				case 'u': login = v; break;
				case 'A': agent = v; break;
				case 'X': method = v; break;
				case 'C': resume = 1; break;
				}
				break;
			}
			switch (*p) {
			case 'q': if (!wget) usage(); quiet = 1; break;
			case 'c': if (!wget) usage(); resume = 1; break;
			case 'S': if (wget) head = 1; else show_errors = 1; break;
			case 'O': own_name = 1; break;
			case 's': if (wget) usage(); quiet = 1; break;
			case 'L': if (wget) usage(); follow = 1; break;
			case 'I': if (wget) usage(); head = 1; break;
			case 'i': if (wget) usage(); with_headers = 1; break;
			case 'f': if (wget) usage(); fail = 1; break;
			default: usage();
			}
		}
	}
	if (!address)
		usage();
	if ((r = parse(&at, address)))
		return finish(r);
	if (own_name && !head) {
		char *n = name_from(&at);
		out_name = wget && !resume ? unused_name(n) : n;
	}
	if (resume) {
		if (!out_name)
			usage();
		if (stat(out_name, &st) == 0)
			offset = st.st_size;
	}
	for (;;) {
		r = get();
		hang_up();
		/* A weak signal: go on where it stopped */
		if (!(wget && (r == E_CUT || r == E_TIME) && out != 1 && ++tries < TRIES))
			break;
		offset += got;
		got = 0;
		sleep(PAUSE);
	}
#ifdef STACK_TEST
	extern int stack_free(void);
	fprintf(stderr, "%d of the stack never used\n", stack_free());
#endif
	if (out != 1 && close(out) == -1 && !r)
		r = E_WRITE;
	if (!r && wget && out != 1 && !quiet)
		fprintf(stderr, "saved as %s\n", out_name);
	return finish(r);
}
