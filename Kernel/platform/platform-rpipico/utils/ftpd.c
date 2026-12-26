/*
 * ftpd: an FTP server, to copy files to and from the PicoCalc.
 *
 * The name and password are ftp_user= and ftp_password= in /etc/ftpd.conf. If it
 * is not there it is made, from config_ftp.conf in the root of the card. Whoever
 * knows them can change every file here.
 *
 * A file that comes in gets another name until all of it is there, so a lost
 * connection never leaves half a program.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <dirent.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifdef ON_PC
#include <stdint.h>
struct ftp_login { char user[32]; char password[64]; };
#define PORT 2121
#else
#include <sys/ioctl.h>
#include "../pico_ioctl.h"
#define PORT 21
#endif

#ifndef CONF
#define CONF "/etc/ftpd.conf"
#endif
#define IDLE 300		/* seconds without a command */
#define STALL 60		/* seconds without any data */
#define PATH 256
#define HALF ".ftp"		/* the end of the name until it is complete */

static struct ftp_login login;
static int ctl, pasv = -1;
static char line[PATH + 16], out[PATH + 64], from[PATH], half[PATH + 8], cwd[PATH];
static char buf[4096];
static int in_have, in_at;
static char in[256];
static uint32_t rest;
static struct sockaddr_in to;	/* PORT */
static int have_port;

static void leave(int s)
{
	(void)s;
	if (half[0])
		unlink(half);
	_exit(0);
}

static int put(int fd, const char *p, int n)
{
	while (n) {
		int r = write(fd, p, n);
		if (r <= 0)
			return -1;
		p += r;
		n -= r;
	}
	return 0;
}

static void say(const char *s)
{
	int n = strlen(s);

	memmove(out, s, n);
	out[n++] = '\r';
	out[n++] = '\n';
	if (put(ctl, out, n))
		leave(0);
}

static void close_pasv(void)
{
	if (pasv >= 0)
		close(pasv);
	pasv = -1;
	have_port = 0;
}

static void failed(void)
{
	char e[80];

	snprintf(e, sizeof(e), "550 %s", strerror(errno));
	say(e);
	/* What was opened for it is of no use to the next command */
	close_pasv();
}

/* One command, without the end of the line. Too long: it is cut. */
static void get_line(void)
{
	unsigned n = 0;

	alarm(IDLE);
	for (;;) {
		char c;
		if (in_at == in_have) {
			in_have = read(ctl, in, sizeof(in));
			in_at = 0;
			if (in_have <= 0)
				leave(0);
		}
		c = in[in_at++];
		if (c == '\n')
			break;
		if (c != '\r' && c && n < sizeof(line) - 1)
			line[n++] = c;
	}
	line[n] = 0;
	alarm(0);
}

static void passive(int extended)
{
	struct sockaddr_in a;
	socklen_t n = sizeof(a);
	unsigned char *ip = (unsigned char *)&a.sin_addr, *p = (unsigned char *)&a.sin_port;
	char s[80];
	int port;

	close_pasv();
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	pasv = socket(AF_INET, SOCK_STREAM, 0);
	if (pasv < 0 || bind(pasv, (struct sockaddr *)&a, sizeof(a)) || listen(pasv, 1) ||
	    getsockname(pasv, (struct sockaddr *)&a, &n)) {
		close_pasv();
		say("425 No socket for it");
		return;
	}
	port = p[0] << 8 | p[1];
	n = sizeof(a);
	getsockname(ctl, (struct sockaddr *)&a, &n);
	if (extended)
		snprintf(s, sizeof(s), "229 Extended passive (|||%d|)", port);
	else
		snprintf(s, sizeof(s), "227 Passive (%d,%d,%d,%d,%d,%d)", ip[0], ip[1], ip[2], ip[3], port >> 8, port & 255);
	say(s);
}

/* Only to where the commands come from, or it could be used against others */
static void active(char *a)
{
	unsigned v[6];
	struct sockaddr_in peer;
	socklen_t n = sizeof(peer);
	unsigned char *ip = (unsigned char *)&to.sin_addr, *p = (unsigned char *)&to.sin_port;
	int i;

	close_pasv();
	if (sscanf(a, "%u,%u,%u,%u,%u,%u", v, v + 1, v + 2, v + 3, v + 4, v + 5) != 6) {
		say("501 Six numbers, please");
		return;
	}
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	for (i = 0; i < 4; i++)
		ip[i] = v[i];
	p[0] = v[4];
	p[1] = v[5];
	if (getpeername(ctl, (struct sockaddr *)&peer, &n) ||
	    memcmp(&peer.sin_addr, &to.sin_addr, 4) || v[4] < 4) {
		say("501 Not there");
		return;
	}
	have_port = 1;
	say("200 OK");
}

/* The connection for data, or -1 with the answer given */
static int data_open(void)
{
	int d = -1;

	if (pasv < 0 && !have_port) {
		say("425 PASV or PORT first");
		return -1;
	}
	say("150 Here it comes");
	alarm(STALL);
	if (pasv >= 0) {
		struct sockaddr_in a, peer;
		socklen_t n = sizeof(a);

		d = accept(pasv, (struct sockaddr *)&a, &n);
		n = sizeof(peer);
		if (d >= 0 && (getpeername(ctl, (struct sockaddr *)&peer, &n) ||
		    memcmp(&a.sin_addr, &peer.sin_addr, 4))) {
			close(d);
			d = -1;
		}
	} else {
		d = socket(AF_INET, SOCK_STREAM, 0);
		if (d >= 0 && connect(d, (struct sockaddr *)&to, sizeof(to))) {
			close(d);
			d = -1;
		}
	}
	alarm(0);
	close_pasv();
	if (d < 0)
		say("425 No data connection");
	return d;
}

static void send_file(char *name)
{
	struct stat st;
	int fd = open(name, O_RDONLY), d, n = 0, bad = 0;

	if (fd < 0 || fstat(fd, &st)) {
		failed();
		if (fd >= 0)
			close(fd);
		return;
	}
	if (!S_ISREG(st.st_mode)) {
		say("550 Not a file");
		close(fd);
		close_pasv();
		return;
	}
	if (rest)
		lseek(fd, rest, SEEK_SET);
	d = data_open();
	if (d >= 0) {
		while (!bad && (n = read(fd, buf, sizeof(buf))) > 0) {
			alarm(STALL);
			bad = put(d, buf, n);
		}
		alarm(0);
		close(d);
		say(bad || n < 0 ? "426 Did not get through" : "226 Done");
	}
	close(fd);
}

static void take_file(char *name, int append)
{
	struct stat st;
	int mode = 0644, fd, d, n, used = 0, bad = 0, there;

	there = stat(name, &st) == 0;
	if (there && !S_ISREG(st.st_mode)) {
		say("553 There is something else with that name");
		close_pasv();
		return;
	}
	if (there)
		mode = st.st_mode & 07777;
	if (append || rest) {
		/* These go on with the file itself */
		fd = open(name, O_WRONLY | O_CREAT, mode);
		if (fd >= 0)
			lseek(fd, append ? 0 : rest, append ? SEEK_END : SEEK_SET);
	} else {
		snprintf(half, sizeof(half), "%s" HALF, name);
		fd = open(half, O_WRONLY | O_CREAT | O_TRUNC, mode);
	}
	if (fd < 0) {
		half[0] = 0;
		failed();
		return;
	}
	d = data_open();
	if (d < 0)
		bad = 2;
	else {
		/* Whole buffers, so that the card gets whole blocks */
		do {
			alarm(STALL);
			n = read(d, buf + used, sizeof(buf) - used);
			if (n > 0)
				used += n;
			if (used == sizeof(buf) || (n <= 0 && used)) {
				if (put(fd, buf, used))
					bad = 1;
				used = 0;
			}
		} while (n > 0 && !bad);
		alarm(0);
		if (n < 0)
			bad = 1;
		close(d);
	}
	if (close(fd))
		bad = 1;
	if (half[0]) {
		if (!bad) {
			chmod(half, mode);
			if (there)
				chown(half, st.st_uid, st.st_gid);
			if (rename(half, name))
				bad = 1;
		}
		if (bad)
			unlink(half);
		half[0] = 0;
	}
	if (bad != 2)
		say(bad ? "451 It was not kept (is the disk full?)" : "226 Done");
}

static void list(char *name, int full)
{
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	static const char bits[] = "rwxrwxrwx";
	struct dirent *e;
	struct stat st;
	struct tm *t;
	time_t now;
	DIR *dir;
	int d, used = 0, i, single;
	char p[PATH + 34], when[24], m[11];

	/* Some clients send options, as for ls */
	while (*name == '-') {
		while (*name && *name != ' ')
			name++;
		while (*name == ' ')
			name++;
	}
	if (!*name)
		name = ".";
	if (stat(name, &st)) {
		failed();
		return;
	}
	single = !S_ISDIR(st.st_mode);
	dir = single ? NULL : opendir(name);
	if (!single && !dir) {
		failed();
		return;
	}
	d = data_open();
	if (d < 0) {
		if (dir)
			closedir(dir);
		return;
	}
	time(&now);
	for (;;) {
		const char *show = name;

		if (!single) {
			e = readdir(dir);
			if (!e)
				break;
			show = e->d_name;
			if (!strcmp(show, ".") || !strcmp(show, ".."))
				continue;
			snprintf(p, sizeof(p), "%s/%s", name, show);
			if (stat(p, &st))
				continue;
		}
		if (used > (int)sizeof(buf) - 320) {
			alarm(STALL);
			if (put(d, buf, used))
				break;
			used = 0;
		}
		if (full) {
			m[0] = S_ISDIR(st.st_mode) ? 'd' : S_ISREG(st.st_mode) ? '-' : S_ISCHR(st.st_mode) ? 'c' : S_ISBLK(st.st_mode) ? 'b' : 'p';
			for (i = 0; i < 9; i++)
				m[i + 1] = st.st_mode & (0400 >> i) ? bits[i] : '-';
			m[10] = 0;
			t = localtime(&st.st_mtime);
			/* The year, if it is not from the last half year */
			if (now - st.st_mtime > 15552000L || st.st_mtime > now + 86400L)
				snprintf(when, sizeof(when), "%.3s %2d  %d", months + 3 * t->tm_mon, t->tm_mday, t->tm_year + 1900);
			else
				snprintf(when, sizeof(when), "%.3s %2d %02d:%02d", months + 3 * t->tm_mon, t->tm_mday, t->tm_hour, t->tm_min);
			used += snprintf(buf + used, 80, "%s %3d %-5d %-5d %9ld %s ", m, (int)st.st_nlink, (int)st.st_uid, (int)st.st_gid, (long)st.st_size, when);
		}
		used += snprintf(buf + used, 240, "%s\r\n", show);
		if (single)
			break;
	}
	alarm(STALL);
	i = used ? put(d, buf, used) : 0;
	alarm(0);
	close(d);
	if (dir)
		closedir(dir);
	say(i ? "426 Did not get through" : "226 Done");
}

static void where(void)
{
	char s[PATH + 8];

	if (!getcwd(cwd, sizeof(cwd)))
		strcpy(cwd, "/");
	snprintf(s, sizeof(s), "257 \"%s\"", cwd);
	say(s);
}

static void done(int r)
{
	if (r)
		failed();
	else
		say("250 OK");
}

/* As slow for a wrong name as for a wrong password, and right only if all is */
static int same(const char *a, const char *b, int n)
{
	int d = 0, i, ea = 0, eb = 0;

	for (i = 0; i < n; i++) {
		char x = ea ? 0 : a[i], y = eb ? 0 : b[i];
		d |= x ^ y;
		ea |= !x;
		eb |= !y;
	}
	return !d;
}

static void serve(void)
{
	char user[32], c[5], *a;
	int in_ok = 0, tries = 0, i;
	uint32_t next_rest;
	struct stat st;

	user[0] = 0;
	signal(SIGALRM, leave);
	say("220 FUZIX on the PicoCalc");
	for (;;) {
		get_line();
		for (a = line, i = 0; *a && *a != ' '; a++)
			if (i < 4)
				c[i++] = *a & ~32;
		c[i] = 0;
		while (*a == ' ')
			a++;
#define IS(x) (!strcmp(c, x))
		next_rest = 0;
		if (IS("QUIT")) {
			say("221 Bye");
			return;
		} else if (IS("USER")) {
			in_ok = 0;
			strncpy(user, a, sizeof(user) - 1);
			user[sizeof(user) - 1] = 0;
			say("331 And the password?");
		} else if (IS("PASS")) {
			char pass[64];
			strncpy(pass, a, sizeof(pass) - 1);
			pass[sizeof(pass) - 1] = 0;
			in_ok = same(user, login.user, sizeof(user)) & same(pass, login.password, sizeof(pass));
			memset(pass, 0, sizeof(pass));
			memset(line, 0, sizeof(line));
			if (in_ok) {
				say("230 Welcome");
				continue;
			}
			sleep(2);
			say("530 No");
			if (++tries == 3)
				return;
		} else if (IS("SYST"))
			say("215 UNIX Type: L8");
		else if (IS("NOOP"))
			say("200 OK");
		else if (IS("FEAT")) {
			say("211-Has");
			say(" EPSV\r\n PASV\r\n REST STREAM\r\n SIZE");
			say("211 End");
		} else if (!in_ok)
			say("530 USER and PASS first");
		else if (IS("TYPE") || IS("MODE") || IS("STRU") || IS("ALLO"))
			say("200 Everything goes as it is");
		else if (IS("OPTS"))
			say("501 No options");
		else if (IS("PWD") || IS("XPWD"))
			where();
		else if (IS("PASV"))
			passive(0);
		else if (IS("EPSV"))
			passive(1);
		else if (IS("PORT"))
			active(a);
		else if (IS("ABOR")) {
			close_pasv();
			say("226 OK");
		} else if (IS("CDUP"))
			done(chdir(".."));
		else if (IS("LIST"))
			list(a, 1);
		else if (IS("NLST"))
			list(a, 0);
		else if (IS("REST")) {
			next_rest = strtoul(a, NULL, 10);
			say("350 From there");
		} else if (strlen(a) > PATH - 8)
			say("553 Too long a name");
		else if (!*a)
			say(strlen(c) == 4 || strlen(c) == 3 ? "501 Which one?" : "500 What?");
		else if (IS("CWD"))
			done(chdir(a));
		else if (IS("RETR"))
			send_file(a);
		else if (IS("STOR"))
			take_file(a, 0);
		else if (IS("APPE"))
			take_file(a, 1);
		else if (IS("DELE"))
			done(unlink(a));
		else if (IS("MKD") || IS("XMKD")) {
			if (mkdir(a, 0755))
				failed();
			else
				say("257 Made");
		} else if (IS("RMD") || IS("XRMD"))
			done(rmdir(a));
		else if (IS("RNFR")) {
			if (stat(a, &st))
				failed();
			else {
				strcpy(from, a);
				say("350 To what?");
			}
		} else if (IS("RNTO")) {
			if (!from[0])
				say("503 RNFR first");
			else
				done(rename(from, a));
			from[0] = 0;
		} else if (IS("SIZE")) {
			if (stat(a, &st))
				failed();
			else if (!S_ISREG(st.st_mode))
				say("550 Not a file");
			else {
				char s[24];
				snprintf(s, sizeof(s), "213 %lu", (unsigned long)st.st_size);
				say(s);
			}
		} else
			say("502 Not here");
		rest = next_rest;
	}
}

/* From config_ftp.conf on the card. The kernel gives only these two. */
static int card_login(void)
{
#ifdef ON_PC
	strcpy(login.user, "me");
	strcpy(login.password, "secret");
	return 0;
#else
	int fd = open("/dev/sys", O_RDONLY);
	int r = fd < 0 ? -1 : ioctl(fd, PICOIOC_FTP_LOGIN, &login);

	if (fd >= 0)
		close(fd);
	return r;
#endif
}

/* The value, if the line is for this name */
static void setting(const char *l, const char *name, char *to, int size)
{
	int n = strlen(name);

	if (strncmp(l, name, n) || l[n] != '=')
		return;
	l += n + 1;
	/* Too long: none, and not a part of it */
	if (strlen(l) < size)
		strcpy(to, l);
	else
		*to = 0;
}

/* 0: there is a login. Else what is wrong has been said. */
static int get_login(void)
{
	char *l;
	int fd = open(CONF, O_RDONLY), n;

	if (fd >= 0) {
		n = read(fd, buf, sizeof(buf) - 1);
		close(fd);
		buf[n < 0 ? 0 : n] = 0;
		for (l = strtok(buf, "\r\n"); l; l = strtok(NULL, "\r\n")) {
			setting(l, "ftp_user", login.user, sizeof(login.user));
			setting(l, "ftp_password", login.password, sizeof(login.password));
		}
		memset(buf, 0, sizeof(buf));
		if (login.user[0] && login.password[0])
			return 0;
		fputs("ftpd: " CONF " needs ftp_user= and ftp_password=\n", stderr);
		return -1;
	}
	if (errno != ENOENT) {
		perror(CONF);
		return -1;
	}
	if (card_login()) {
		if (errno == ENOENT)
			fputs("ftpd: no config_ftp.conf on the card\n", stderr);
		else if (errno == EINVAL)
			fputs("ftpd: config_ftp.conf needs ftp_user= and ftp_password=\n", stderr);
		else
			perror("ftpd");
		return -1;
	}
	/* Keep them here. Only root may read it. */
	fd = open(CONF, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (fd >= 0) {
		n = snprintf(buf, sizeof(buf), "ftp_user=%s\nftp_password=%s\n", login.user, login.password);
		if (put(fd, buf, n) | close(fd))
			unlink(CONF);
		memset(buf, 0, sizeof(buf));
	}
	return 0;
}

int main(int argc, char *argv[])
{
	struct sockaddr_in a;
	int s, i;

	if (argc > 1) {
		fputs("usage: ftpd\n", stderr);
		return 1;
	}
	if (get_login())
		return 1;
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0) {
		fputs("ftpd: no network, type wifi on first\n", stderr);
		return 1;
	}
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(PORT);
	i = 1;
#ifdef ON_PC
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &i, sizeof(i));
#endif
	if (bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 4)) {
		perror("ftpd");
		return 1;
	}
	/* In the background from here */
	i = fork();
	if (i < 0) {
		perror("ftpd");
		return 1;
	}
	if (i) {
		puts("ftpd: ready");
		return 0;
	}
#ifndef ON_PC
	setpgrp();
#endif
	signal(SIGINT, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	signal(SIGQUIT, SIG_IGN);
	signal(SIGPIPE, SIG_IGN);
	/* Who is done leaves at once, and does not keep a place in the process table
	   until the next visitor */
	signal(SIGCHLD, SIG_IGN);
	for (i = 0; i < 3; i++)
		close(i);
	open("/dev/null", O_RDWR);
	dup(0);
	dup(0);
	chdir("/");
	umask(022);
	for (;;) {
		ctl = accept(s, NULL, NULL);
		while (waitpid(-1, NULL, WNOHANG) > 0);
		if (ctl < 0) {
			sleep(1);
			continue;
		}
		i = fork();
		if (i == 0) {
			close(s);
			serve();
			_exit(0);
		}
		if (i < 0)
			put(ctl, "421 No memory\r\n", 15);
		close(ctl);
	}
}
