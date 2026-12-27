/*
 * sftp-server: the files of this computer for sftp, scp and WinSCP. sshd starts
 * it, and the two talk over its standard input and output.
 *
 * Version 3 of the protocol (draft-ietf-secsh-filexfer-02). It never holds more than
 * a small piece of a file in memory: what comes to be written goes straight on, and
 * of what is asked for it gives at most READ_MOST, for the other side to ask again.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <time.h>
#include <utime.h>
#include <sys/types.h>
#include <sys/stat.h>

enum { INIT = 1, VERSION, OPEN, CLOSE, READ, WRITE, LSTAT, FSTAT, SETSTAT, FSETSTAT,
	OPENDIR, READDIR, REMOVE, MKDIR, RMDIR, REALPATH, STAT, RENAME, READLINK, SYMLINK,
	STATUS = 101, HANDLE, DATA, NAME, ATTRS, EXTENDED = 200, EXTENDED_REPLY };
enum { OK, END, NO_FILE, DENIED, FAILURE, BAD_MESSAGE, UNSUPPORTED = 8 };

#define A_SIZE	1
#define A_OWNER	2
#define A_MODE	4
#define A_TIME	8
#define A_MORE	0x80000000UL

#define READ_MOST	4096
#define WRITE_MOST	16384	/* what we say. More works too */
#define NAME_MOST	256	/* of a path */
#define FILES		6

static struct { int fd; DIR *dir; char *path; } files[FILES];

static uint8_t in[2048];	/* what has come */
static unsigned in_at, in_end;
static uint32_t left;		/* of this message */

static uint8_t out[READ_MOST + 32];
static unsigned out_n;

/* The other side has gone, or makes no sense */
static void quit(int code)
{
	exit(code);
}

static void fill(void)
{
	int n;

	do n = read(0, in, sizeof(in));
	while (n == -1 && errno == EINTR);
	if (n <= 0)
		quit(n == 0 ? 0 : 1);
	in_at = 0;
	in_end = n;
}

static uint8_t get(void)
{
	if (left == 0)
		quit(1);
	left--;
	if (in_at == in_end)
		fill();
	return in[in_at++];
}

static uint32_t get32(void)
{
	uint32_t v = 0;
	int i;

	for (i = 0; i < 4; i++)
		v = v << 8 | get();
	return v;
}

/* Files here can not be over 2 GB */
static int get64(uint32_t *v)
{
	uint32_t high = get32();

	*v = get32();
	return high || (*v & 0x80000000UL) ? -1 : 0;
}

/* Too long, or with a 0 in it: -1 */
static int get_text(char *to, unsigned size)
{
	uint32_t n = get32(), i;
	int bad = n >= size;

	for (i = 0; i < n; i++) {
		char c = get();
		if (c == 0)
			bad = 1;
		if (i < size - 1)
			to[i] = c;
	}
	to[n < size ? n : size - 1] = 0;
	return bad ? -1 : 0;
}

static void put(uint8_t v) { out[out_n++] = v; }
static void put32(uint32_t v) { put(v >> 24); put(v >> 16); put(v >> 8); put(v); }

static void put_text(const char *s)
{
	unsigned n = strlen(s);

	put32(n);
	memcpy(out + out_n, s, n);
	out_n += n;
}

static void begin(int type, uint32_t id)
{
	out_n = 4;
	put(type);
	put32(id);
}

static void send(void)
{
	unsigned at = 0, n = out_n;
	int r;

	out_n = 0;
	put32(n - 4);
	while (at < n) {
		r = write(1, out + at, n - at);
		if (r == -1 && errno == EINTR)
			continue;
		if (r <= 0)
			quit(1);
		at += r;
	}
}

static void status(uint32_t id, int code, const char *why)
{
	begin(STATUS, id);
	put32(code);
	put_text(why);
	put_text("");
	send();
}

/* How the last call went */
static void result(uint32_t id, int r)
{
	int e = errno;

	if (r == 0)
		status(id, OK, "");
	else
		status(id, e == ENOENT ? NO_FILE : e == EACCES || e == EPERM ? DENIED : FAILURE,
			strerror(e));
}

struct attrs { uint32_t flags, size, uid, gid, mode, atime, mtime; int too_big; };

static void get_attrs(struct attrs *a)
{
	char skip[4];
	uint32_t n;

	memset(a, 0, sizeof(*a));
	a->flags = get32();
	if (a->flags & A_SIZE)
		a->too_big = get64(&a->size);
	if (a->flags & A_OWNER) {
		a->uid = get32();
		a->gid = get32();
	}
	if (a->flags & A_MODE)
		a->mode = get32();
	if (a->flags & A_TIME) {
		a->atime = get32();
		a->mtime = get32();
	}
	if (a->flags & A_MORE)
		for (n = get32(); n; n--) {
			get_text(skip, sizeof(skip));
			get_text(skip, sizeof(skip));
		}
}

static void put_attrs(const struct stat *s)
{
	put32(A_SIZE | A_OWNER | A_MODE | A_TIME);
	put32(0);
	put32(s->st_size);
	put32(s->st_uid);
	put32(s->st_gid);
	put32(s->st_mode);
	put32(s->st_atime);
	put32(s->st_mtime);
}

static int set_attrs(const char *path, const struct attrs *a)
{
	struct utimbuf t;
	int fd, r;

	if (a->flags & A_SIZE) {
		if (a->too_big) {
			errno = EFBIG;
			return -1;
		}
		fd = open(path, O_WRONLY);
		if (fd == -1)
			return -1;
		r = ftruncate(fd, a->size);
		close(fd);
		if (r)
			return -1;
	}
	if ((a->flags & A_MODE) && chmod(path, a->mode & 07777))
		return -1;
	if (a->flags & A_TIME) {
		t.actime = a->atime;
		t.modtime = a->mtime;
		if (utime(path, &t))
			return -1;
	}
	if ((a->flags & A_OWNER) && chown(path, a->uid, a->gid))
		return -1;
	return 0;
}

/* As ls -l shows it: people see this line */
static void put_line(const char *name, const struct stat *s)
{
	static const char bits[] = "rwxrwxrwx";
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	char line[128], mode[11];
	struct tm *t;
	time_t when = s->st_mtime, now;
	int i;

	mode[0] = S_ISDIR(s->st_mode) ? 'd' : S_ISCHR(s->st_mode) ? 'c' : S_ISBLK(s->st_mode) ? 'b' :
		S_ISFIFO(s->st_mode) ? 'p' : '-';
	for (i = 0; i < 9; i++)
		mode[i + 1] = s->st_mode >> (8 - i) & 1 ? bits[i] : '-';
	mode[10] = 0;
	time(&now);
	t = localtime(&when);
	i = sprintf(line, "%s %3u %-8u %-8u %8lu ", mode, (unsigned)s->st_nlink, (unsigned)s->st_uid,
		(unsigned)s->st_gid, (unsigned long)s->st_size);
	if (t) {
		i += sprintf(line + i, "%.3s %2d ", months + 3 * t->tm_mon, t->tm_mday);
		if (now - when > 180L * 86400 || when > now + 86400)
			i += sprintf(line + i, "%5d ", t->tm_year + 1900);
		else
			i += sprintf(line + i, "%02d:%02d ", t->tm_hour, t->tm_min);
	}
	strncpy(line + i, name, sizeof(line) - 1 - i);
	line[sizeof(line) - 1] = 0;
	put_text(line);
}

/* The number of a handle, or -1 */
static int get_handle(void)
{
	char h[8];
	int n;

	if (get_text(h, sizeof(h)) || h[0] < '0' || h[0] >= '0' + FILES || h[1])
		return -1;
	n = h[0] - '0';
	return files[n].path ? n : -1;
}

static void new_handle(uint32_t id, const char *path, int fd, DIR *dir)
{
	char h[2] = "0";
	int i;

	if (fd == -1 && !dir) {
		result(id, -1);
		return;
	}
	for (i = 0; i < FILES && files[i].path; i++);
	if (i == FILES || !(files[i].path = strdup(path))) {
		if (dir)
			closedir(dir);
		else
			close(fd);
		status(id, FAILURE, "too many open files");
		return;
	}
	files[i].fd = fd;
	files[i].dir = dir;
	h[0] += i;
	begin(HANDLE, id);
	put_text(h);
	send();
}

static void do_open(uint32_t id, const char *path)
{
	uint32_t f = get32();
	struct attrs a;
	int how = (f & 3) == 3 ? O_RDWR : f & 2 ? O_WRONLY : O_RDONLY;

	get_attrs(&a);
	if (f & 4) how |= O_APPEND;
	if (f & 8) how |= O_CREAT;
	if (f & 16) how |= O_TRUNC;
	if (f & 32) how |= O_EXCL;
	new_handle(id, path, open(path, how, a.flags & A_MODE ? a.mode & 07777 : 0666), NULL);
}

static void do_read(uint32_t id, int h)
{
	uint32_t at, n;
	int bad = get64(&at), r;

	n = get32();
	if (h == -1 || files[h].dir) {
		status(id, FAILURE, "bad handle");
		return;
	}
	if (n > READ_MOST)
		n = READ_MOST;
	begin(DATA, id);
	r = bad ? 0 : lseek(files[h].fd, at, SEEK_SET) == -1 ? -1 : read(files[h].fd, out + 13, n);
	if (r == -1) {
		result(id, -1);
	} else if (r == 0) {
		status(id, END, "end of file");
	} else {
		put32(r);
		out_n += r;
		send();
	}
}

static void do_write(uint32_t id, int h)
{
	uint32_t at, n, part;
	int bad = get64(&at), r = 0;

	n = get32();
	if (n > left)
		quit(1);
	if (h == -1 || files[h].dir)
		errno = EBADF, r = -1;
	else if (bad)
		errno = EFBIG, r = -1;
	else if (lseek(files[h].fd, at, SEEK_SET) == -1)
		r = -1;
	/* It has to be read, also when it can not be written */
	while (n) {
		if (in_at == in_end)
			fill();
		part = in_end - in_at < n ? in_end - in_at : n;
		if (r == 0) {
			int w = write(files[h].fd, in + in_at, part);
			if (w != (int)part) {
				if (w >= 0)
					errno = ENOSPC;
				r = -1;
				bad = errno;
			}
		}
		in_at += part;
		left -= part;
		n -= part;
	}
	if (r && bad > 0)
		errno = bad;
	result(id, r);
}

static void do_readdir(uint32_t id, int h)
{
	static char path[NAME_MOST + 40];
	struct dirent *e;
	struct stat s;
	unsigned at;
	int n = 0;

	if (h == -1 || !files[h].dir) {
		status(id, FAILURE, "bad handle");
		return;
	}
	begin(NAME, id);
	at = out_n;
	put32(0);
	while (n < 16 && out_n + 32 + 128 + 64 < sizeof(out) && (e = readdir(files[h].dir)) != NULL) {
		if (strlen(e->d_name) > 31 && sizeof(e->d_name) < 40)
			continue;
		if (strlen(e->d_name) + out_n + 220 > sizeof(out))
			continue;
		snprintf(path, sizeof(path), "%s/%s", files[h].path, e->d_name);
		if (lstat(path, &s))
			continue;
		put_text(e->d_name);
		put_line(e->d_name, &s);
		put_attrs(&s);
		n++;
	}
	if (n == 0) {
		status(id, END, "no more");
		return;
	}
	out[at + 3] = n;
	send();
}

static void one_name(uint32_t id, const char *name)
{
	begin(NAME, id);
	put32(1);
	put_text(name);
	put_text(name);
	put32(0);
	send();
}

/* From the top, without . and .. */
static void do_realpath(uint32_t id, const char *path)
{
	static char full[2 * NAME_MOST + 2];
	char *from, *to, *word;

	full[0] = 0;
	if (path[0] != '/' && getcwd(full, NAME_MOST) == NULL) {
		result(id, -1);
		return;
	}
	strcat(full, "/");
	strcat(full, path);
	for (from = to = full; *from;) {
		while (*from == '/')
			from++;
		for (word = from; *from && *from != '/'; from++);
		if (from == word || (from - word == 1 && word[0] == '.'))
			continue;
		if (from - word == 2 && word[0] == '.' && word[1] == '.') {
			while (to > full && *--to != '/');
			continue;
		}
		*to++ = '/';
		memmove(to, word, from - word);
		to += from - word;
	}
	if (to == full)
		*to++ = '/';
	*to = 0;
	one_name(id, full);
}

static void do_rename(uint32_t id, int over)
{
	static char a[NAME_MOST], b[NAME_MOST];
	struct stat s;
	int bad = get_text(a, sizeof(a));

	bad |= get_text(b, sizeof(b));
	if (bad)
		status(id, FAILURE, "name too long");
	else if (!over && lstat(b, &s) == 0)
		status(id, FAILURE, "there is one with that name");
	else
		result(id, rename(a, b));
}

static void do_extended(uint32_t id)
{
	char what[40];
	int bad = get_text(what, sizeof(what)), h;

	if (!bad && strcmp(what, "posix-rename@openssh.com") == 0) {
		do_rename(id, 1);
	} else if (!bad && strcmp(what, "fsync@openssh.com") == 0) {
		h = get_handle();
		sync();
		status(id, h == -1 ? FAILURE : OK, "");
	} else if (!bad && strcmp(what, "limits@openssh.com") == 0) {
		/* A whole message, what can be read and written at once, and open files */
		begin(EXTENDED_REPLY, id);
		put32(0); put32(34000);
		put32(0); put32(READ_MOST);
		put32(0); put32(WRITE_MOST);
		put32(0); put32(FILES);
		send();
	} else
		status(id, UNSUPPORTED, "not supported");
}

static void one(void)
{
	static char path[NAME_MOST];
	struct stat s;
	struct attrs a;
	uint32_t id;
	int type, h, r;

	left = 4;
	left = get32();
	if (left == 0 || left > 300000UL)
		quit(1);
	type = get();
	id = get32();	/* or the version */
	switch (type) {
	case INIT:
		begin(VERSION, 3);
		put_text("posix-rename@openssh.com");
		put_text("1");
		put_text("fsync@openssh.com");
		put_text("1");
		put_text("limits@openssh.com");
		put_text("1");
		send();
		break;
	case CLOSE:
	case READ:
	case WRITE:
	case FSTAT:
	case FSETSTAT:
	case READDIR:
		h = get_handle();
		if (type == READ)
			do_read(id, h);
		else if (type == WRITE)
			do_write(id, h);
		else if (type == READDIR)
			do_readdir(id, h);
		else if (h == -1)
			status(id, FAILURE, "bad handle");
		else if (type == FSETSTAT) {
			get_attrs(&a);
			result(id, set_attrs(files[h].path, &a));
		} else if (type == FSTAT) {
			if (files[h].dir ? stat(files[h].path, &s) : fstat(files[h].fd, &s))
				result(id, -1);
			else {
				begin(ATTRS, id);
				put_attrs(&s);
				send();
			}
		} else {
			r = files[h].dir ? closedir(files[h].dir) : close(files[h].fd);
			free(files[h].path);
			files[h].path = NULL;
			result(id, r);
		}
		break;
	case OPEN:
	case LSTAT:
	case STAT:
	case SETSTAT:
	case OPENDIR:
	case REMOVE:
	case MKDIR:
	case RMDIR:
	case REALPATH:
	case READLINK:
		if (get_text(path, sizeof(path))) {
			status(id, FAILURE, "name too long");
			break;
		}
		if (path[0] == 0)
			strcpy(path, ".");
		switch (type) {
		case OPEN:
			do_open(id, path);
			break;
		case LSTAT:
		case STAT:
			if (type == STAT ? stat(path, &s) : lstat(path, &s))
				result(id, -1);
			else {
				begin(ATTRS, id);
				put_attrs(&s);
				send();
			}
			break;
		case SETSTAT:
			get_attrs(&a);
			result(id, set_attrs(path, &a));
			break;
		case OPENDIR:
			new_handle(id, path, -1, opendir(path));
			break;
		case REMOVE:
			/* unlink() may take a directory from root */
			if (lstat(path, &s) == 0 && S_ISDIR(s.st_mode)) {
				errno = EISDIR;
				result(id, -1);
			} else
				result(id, unlink(path));
			break;
		case MKDIR:
			get_attrs(&a);
			result(id, mkdir(path, a.flags & A_MODE ? a.mode & 07777 : 0777));
			break;
		case RMDIR:
			result(id, rmdir(path));
			break;
		case REALPATH:
			do_realpath(id, path);
			break;
		default:
			status(id, UNSUPPORTED, "no links here");
		}
		break;
	case RENAME:
		do_rename(id, 0);
		break;
	case EXTENDED:
		do_extended(id);
		break;
	default:
		status(id, UNSUPPORTED, "not supported");
	}
	/* What we did not look at */
	while (left)
		get();
}

int main(int argc, char *argv[])
{
	if (isatty(0)) {
		fputs("sftp-server: sshd starts this for sftp and scp\n", stderr);
		return 1;
	}
	for (;;)
		one();
}
