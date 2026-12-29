/* What the larger commands from BusyBox need of its library, written again for FUZIX */
#include "libbb.h"
#include "bb_archive.h"

struct globals *bb_globals;
char *bb_common_bufsiz1;
smallint bb_got_signal;
const char bb_hexdigits_upcase[] = "0123456789ABCDEF";
const int const_int_0;

void record_signo(int n)
{
	bb_got_signal = n;
	signal(n, record_signo);
}
uint32_t *global_crc32_table;

void setup_common_bufsiz(void)
{
	if (bb_common_bufsiz1 == NULL)
		bb_common_bufsiz1 = xzalloc(COMMON_BUFSIZE);
}

/* ---- Text and memory ---- */

char *xstrndup(const char *s, int n)
{
	char *p;
	int l;

	for (l = 0; l < n && s[l]; l++);
	p = xmalloc(l + 1);
	memcpy(p, s, l);
	p[l] = 0;
	return p;
}

char *stpcpy(char *d, const char *s)
{
	size_t n = strlen(s);

	return (char *)memcpy(d, s, n + 1) + n;
}

/* Room for one more than n, 1 << shift at a time, the new part 0 */
void *xrealloc_vector_(void *p, unsigned size, unsigned n)
{
	unsigned more = 1 << (size >> 8);

	size &= 0xff;
	if (!(n & (more - 1))) {
		p = xrealloc(p, size * (n + more + 1));
		memset((char *)p + n * size, 0, size * (more + 1));
	}
	return p;
}

/* A line from fd: what is behind it is still to be read by others, so byte by byte, or
 * for a file with lseek() */
char *xmalloc_reads(int fd, size_t *max)
{
	char part[128], *s = NULL, *e;
	size_t len = 0;
	int n, k, seeks = lseek(fd, 0, SEEK_CUR) != -1;

	for (;;) {
		n = safe_read(fd, part, seeks ? sizeof(part) : 1);
		if (n < 0)
			bb_perror_msg_and_die("read");
		if (n == 0)
			break;
		e = memchr(part, '\n', n);
		k = e ? e - part : n;
		s = xrealloc(s, len + k + 1);
		memcpy(s + len, part, k);
		s[len += k] = 0;
		if (e) {
			if (k + 1 < n)
				lseek(fd, (off_t)(k + 1 - n), SEEK_CUR);
			break;
		}
	}
	return s;
}

/* ---- Numbers ---- */

int ffs(int n)
{
	int i;

	for (i = 1; n; i++, n = (unsigned)n >> 1)
		if (n & 1)
			return i;
	return 0;
}

const struct suffix_mult bkm_suffixes[] = {
	{ "b", 512 }, { "k", 1024 }, { "m", 1024 * 1024 }, { "", 0 }
};

unsigned long long xstrtoull_range_sfx(const char *s, int base, unsigned long long low, unsigned long long high, const struct suffix_mult *m)
{
	char *end;
	unsigned long long n = bb_strtoull(s, &end, base);

	if (errno == 0 && *end) {
		for (; m && m->mult && strcmp(m->suffix, end); m++);
		if (!m || !m->mult || n > ULLONG_MAX / m->mult)
			errno = EINVAL;
		else
			n *= m->mult;
	}
	if (errno || n < low || n > high)
		bb_error_msg_and_die("invalid number '%s'", s);
	return n;
}

unsigned long long xstrtoull_range(const char *s, int base, unsigned long long low, unsigned long long high)
{
	return xstrtoull_range_sfx(s, base, low, high, NULL);
}

unsigned long long xatoull(const char *s)
{
	return xstrtoull_range(s, 10, 0, ULLONG_MAX);
}

unsigned xatou(const char *s)
{
	return xstrtoull_range(s, 10, 0, UINT_MAX);
}

long long xstrtoll(const char *s, int base)
{
	long long n = bb_strtoll(s, NULL, base);

	if (errno)
		bb_error_msg_and_die("invalid number '%s'", s);
	return n;
}

/* ---- Files ---- */

ssize_t safe_read(int fd, void *p, size_t n)
{
	ssize_t r;

	do
		r = read(fd, p, n);
	while (r < 0 && errno == EINTR);
	return r;
}

ssize_t full_read(int fd, void *p, size_t n)
{
	size_t have = 0;
	ssize_t r;

	while (have < n) {
		r = safe_read(fd, (char *)p + have, n - have);
		if (r < 0)
			return have ? (ssize_t)have : r;
		if (r == 0)
			break;
		have += r;
	}
	return have;
}

int open3_or_warn(const char *name, int flags, int mode)
{
	int fd = open(name, flags, mode);

	if (fd < 0)
		bb_perror_msg("can't open '%s'", name);
	return fd;
}

int xopen3(const char *name, int flags, int mode)
{
	int fd = open3_or_warn(name, flags, mode);

	if (fd < 0)
		exit(xfunc_error_retval);
	return fd;
}

int xopen_stdin(const char *name)
{
	return LONE_DASH(name) ? dup(0) : xopen(name, O_RDONLY);
}

FILE *xfopen_for_read(const char *name)
{
	FILE *f = fopen_or_warn(name, "r");

	if (f == NULL)
		exit(xfunc_error_retval);
	return f;
}

void die_if_ferror(FILE *f, const char *name)
{
	if (ferror(f))
		bb_error_msg_and_die("%s: I/O error", name);
}

FILE *xfopen_stdin(const char *name)
{
	return LONE_DASH(name) ? stdin : xfopen_for_read(name);
}

void xdup2(int from, int to)
{
	if (dup2(from, to) != to)
		bb_perror_msg_and_die("dup2");
}

void xmove_fd(int from, int to)
{
	if (from != to) {
		xdup2(from, to);
		close(from);
	}
}

int xmkstemp(char *name)
{
	int fd = mkstemp(name);

	if (fd < 0)
		bb_perror_msg_and_die("can't make '%s'", name);
	return fd;
}

void xunlink(const char *name)
{
	if (unlink(name))
		bb_perror_msg_and_die("can't remove '%s'", name);
}

void xrename(const char *from, const char *to)
{
	if (rename(from, to))
		bb_perror_msg_and_die("can't rename '%s' to '%s'", from, to);
}

void xfstat(int fd, struct stat *st, const char *name)
{
	if (fstat(fd, st))
		bb_perror_msg_and_die("%s", name);
}

void xchdir(const char *name)
{
	if (chdir(name))
		bb_perror_msg_and_die("can't change to '%s'", name);
}

long long bb_copyfd_eof(int from, int to)
{
	char *p = xmalloc(4096);
	long long all = 0;
	int n;

	while ((n = safe_read(from, p, 4096)) > 0) {
		xwrite(to, p, n);
		all += n;
	}
	free(p);
	if (n < 0)
		bb_perror_msg("read");
	return n < 0 ? -1 : all;
}

/* With all the folders above it. It is good if they are there */
int bb_make_directory(char *name, long mode, int flags)
{
	char *p;
	struct stat st;

	for (p = name + 1; ; p++) {
		if (*p && *p != '/')
			continue;
		if (*p) {
			*p = 0;
			if (stat(name, &st))
				mkdir(name, 0777);
			*p = '/';
			continue;
		}
		if (stat(name, &st) == 0 && S_ISDIR(st.st_mode))
			return 0;
		if (mkdir(name, 0777) == 0)
			return 0;
		bb_perror_msg("can't make folder '%s'", name);
		return -1;
	}
}

void fdprintf(int fd, const char *f, ...)
{
	va_list ap, two;
	char *p;
	int n;

	va_start(ap, f);
	va_copy(two, ap);
	n = vsnprintf(NULL, 0, f, ap);
	p = xmalloc(n + 1);
	vsnprintf(p, n + 1, f, two);
	va_end(two);
	va_end(ap);
	xwrite(fd, p, n);
	free(p);
}

/* ---- gzip ---- */

uint32_t *crc32_new_table_le(void)
{
	uint32_t *t = xmalloc(256 * sizeof(*t)), c;
	int i, k;

	for (i = 0; i < 256; i++) {
		for (c = i, k = 0; k < 8; k++)
			c = c & 1 ? c >> 1 ^ 0xEDB88320UL : c >> 1;
		t[i] = c;
	}
	return t;
}

uint32_t crc32_block_endian0(uint32_t v, const void *p, unsigned n, uint32_t *t)
{
	const unsigned char *s = p;

	while (n--)
		v = t[(v ^ *s++) & 0xff] ^ v >> 8;
	return v;
}

ssize_t transformer_write(transformer_state_t *x, const void *p, size_t n)
{
	xwrite(x->dst_fd, p, n);
	return n;
}

int check_signature16(transformer_state_t *x, unsigned magic)
{
	uint16_t m;

	if (!x->signature_skipped && (full_read(x->src_fd, &m, 2) != 2 || m != magic)) {
		bb_error_msg("this is not from gzip");
		return -1;
	}
	return 0;
}
