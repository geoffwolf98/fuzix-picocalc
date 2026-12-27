/* strace: show the system calls of a program, as it makes them */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <proc.h>
#include "../pico_ioctl.h"

/* What each takes: s its name, S its second one, d a number, o octal, x hex,
   O how to open, B what was read, b what is written, l and L the place in a file,
   n a signal, - nothing to show. After = what it returns, if not a number */
static const struct { const char *name, *takes; } calls[] = {
	{ "_exit", "d" }, { "open", "sOo" }, { "close", "d" }, { "rename", "sS" },
	{ "mknod", "sox" }, { "link", "sS" }, { "unlink", "s" }, { "read", "dBd" },
	{ "write", "dbd" }, { "lseek", "dlw" }, { "chdir", "s" }, { "sync", "" },
	{ "access", "sd" }, { "chmod", "so" }, { "chown", "sdd" }, { "stat", "sx" },
	{ "fstat", "dx" }, { "dup", "d" }, { "getpid", "" }, { "getppid", "" },
	{ "getuid", "" }, { "umask", "o=o" }, { "statfs", "sx" }, { "execve", "sxx" },
	{ "getdirent", "dxd" }, { "setuid", "d" }, { "setgid", "d" }, { "time", "xd" },
	{ "stime", "xd" }, { "ioctl", "dxx" }, { "brk", "x" }, { "sbrk", "d=x" },
	{ "fork", "" }, { "mount", "sSx" }, { "umount", "s" }, { "signal", "nx=x" },
	{ "dup2", "dd" }, { "pause", "d" }, { "alarm", "d" }, { "kill", "dn" },
	{ "pipe", "P" }, { "getgid", "" }, { "times", "x" }, { "utime", "sx" },
	{ "geteuid", "" }, { "getegid", "" }, { "chroot", "s" }, { "fcntl", "ddx" },
	{ "fchdir", "d" }, { "fchmod", "do" }, { "fchown", "ddd" }, { "mkdir", "so" },
	{ "rmdir", "s" }, { "setpgrp", "" }, { "uname", "xd" }, { "waitpid", "dWd" },
	{ "profil", "xddd" }, { "uadmin", "ddx" }, { "nice", "d" }, { "sigdisp", "nd" },
	{ "flock", "dd" }, { "getpgrp", "" }, { "yield", "" }, { "acct", "s" },
	{ "memalloc", "d=x" }, { "memfree", "x" }, { "netcall", "x" }, { "ftruncate", "dx" },
	{ "call68", "xxxx" }, { "call69", "xxxx" }, { "call70", "xxxx" }, { "call71", "xxxx" },
	{ "select", "dx" }, { "setgroups", "dx" }, { "getgroups", "dx" }, { "getrlimit", "dx" },
	{ "setrlimit", "dx" }, { "setpgid", "dd" }, { "setsid", "" }, { "getsid", "d" }
};
#define CALLS	(sizeof(calls) / sizeof(calls[0]))
#define EXIT	0
#define EXECVE	23

static const char *const signals[] = { "0", "HUP", "INT", "QUIT", "ILL", "TRAP", "ABRT",
	"BUS", "FPE", "KILL", "USR1", "SEGV", "USR2", "PIPE", "ALRM", "TERM", "STKFLT",
	"CHLD", "CONT", "STOP", "TSTP", "TTIN", "TTOU" };

/* The last call of each process */
#define MOST	40
static struct trace_record last[MOST];
static uint16_t busy;		/* whose call is on the line that is not finished */
static uint8_t many, count_only, how_long;
static char chosen[CALLS];
static uint8_t choice;
static uint32_t count[CALLS], bad[CALLS], spent[CALLS];
static FILE *o;
static int sys;
static volatile uint8_t stopped;

static void on_signal(int sig)
{
	stopped = 1;
	signal(sig, on_signal);
}

static void put_signal(uint32_t n)
{
	if (n > 0 && n < sizeof(signals) / sizeof(signals[0]))
		fprintf(o, "SIG%s", signals[n]);
	else
		fprintf(o, "%lu", (unsigned long)n);
}

static void put_text(const uint8_t *s, int n, int more)
{
	putc('"', o);
	for (; n--; s++) {
		if (*s == '\n')
			fputs("\\n", o);
		else if (*s == '\r')
			fputs("\\r", o);
		else if (*s == '\t')
			fputs("\\t", o);
		else if (*s == '"' || *s == '\\')
			fprintf(o, "\\%c", *s);
		else if (*s >= ' ' && *s < 127)
			putc(*s, o);
		else
			fprintf(o, "\\%o", *s);
	}
	fputs(more ? "\"..." : "\"", o);
}

static void put_flags(uint32_t f)
{
	static const struct { uint16_t bit; const char *name; } names[] = {
		{ O_CREAT, "CREAT" }, { O_EXCL, "EXCL" }, { O_TRUNC, "TRUNC" },
		{ O_APPEND, "APPEND" }, { O_NOCTTY, "NOCTTY" }, { O_NDELAY, "NDELAY" },
		{ O_CLOEXEC, "CLOEXEC" } };
	unsigned i;

	fputs((f & O_ACCMODE) == O_RDONLY ? "O_RDONLY" : (f & O_ACCMODE) == O_WRONLY ? "O_WRONLY" : "O_RDWR", o);
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		if (f & names[i].bit)
			fprintf(o, "|O_%s", names[i].name);
}

static uint32_t word(const uint8_t *p)
{
	return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* What it takes. Some is only known when it comes back: the first time it stops
   there, and with a second record it goes on from there. */
static void put_args(const struct trace_record *in, const struct trace_record *out)
{
	const char *t = calls[in->call].takes;
	const uint8_t *s = in->text;
	int i, go = !out, n;
	uint32_t a;

	for (i = 0; t[i] && t[i] != '='; i++) {
		int late = strchr("BPW", t[i]) != NULL;

		if (late && !out) {
			if (i)
				fputs(", ", o);
			return;
		}
		if (late)
			go = 1;
		if (!go)
			continue;
		if (i && !(late && out))
			fputs(", ", o);
		a = in->arg[i];
		switch (t[i]) {
		case 's':
		case 'S':
			for (n = 0; s + n < in->text + in->length && s[n]; n++);
			if (s == in->text + in->length)
				fprintf(o, "0x%lx", (unsigned long)a);
			else
				put_text(s, n, s + n == in->text + in->length);
			s += n;
			if (s < in->text + in->length)
				s++;
			break;
		case 'b':
			put_text(in->text, in->length, in->length < a && in->length < in->arg[2]);
			break;
		case 'B':
			if (out->arg[1])
				fprintf(o, "0x%lx", (unsigned long)a);
			else
				put_text(out->text, out->length, out->length < out->arg[0]);
			break;
		case 'P':
			if (out->length == 8)
				fprintf(o, "[%ld, %ld]", (long)word(out->text), (long)word(out->text + 4));
			else
				fprintf(o, "0x%lx", (unsigned long)a);
			break;
		case 'W':
			if (out->length == 4 && (int32_t)out->arg[0] > 0)
				fprintf(o, "[%s %d]", word(out->text) & 255 ? "signal" : "exit",
					(int)(word(out->text) & 255 ? word(out->text) & 127 : word(out->text) >> 8 & 255));
			else
				fprintf(o, "0x%lx", (unsigned long)a);
			break;
		case 'l':
			fprintf(o, "%ld", in->length == 4 ? (long)word(in->text) : 0L);
			break;
		case 'w':
			fputs(a == 0 ? "SEEK_SET" : a == 1 ? "SEEK_CUR" : "SEEK_END", o);
			break;
		case 'O':
			put_flags(a);
			if (!(a & O_CREAT))
				return;
			break;
		case 'n':
			put_signal(a);
			break;
		case 'o':
			fprintf(o, "0%o", (unsigned)(a & 0xffff));
			break;
		case 'x':
			fprintf(o, a ? "0x%lx" : "%lx", (unsigned long)a);
			break;
		default:
			fprintf(o, "%ld", (long)a);
		}
	}
}

static void who(uint16_t pid)
{
	if (many)
		fprintf(o, "[%u] ", pid);
}

static void unfinished(void)
{
	if (busy)
		fputs(" <unfinished ...>\n", o);
	busy = 0;
}

static struct trace_record *slot(uint16_t pid)
{
	static unsigned turn;
	int i, empty = -1;

	for (i = 0; i < MOST; i++) {
		if (last[i].pid == pid)
			return last + i;
		if (!last[i].pid)
			empty = i;
	}
	if (empty == -1)
		empty = turn++ % MOST;
	memset(last + empty, 0, sizeof(last[0]));
	last[empty].kind = TRACE_LEAVE;
	return last + empty;
}

void show(struct trace_record *r)
{
	struct trace_record *l = slot(r->pid);
	const char *back;
	uint32_t t;

	if (r->lost && !count_only) {
		unfinished();
		fprintf(o, "... %u not shown, they came too fast\n", r->lost);
	}
	if (r->call >= CALLS)
		return;
	if (r->kind == TRACE_SIGNAL) {
		if (count_only)
			return;
		unfinished();
		who(r->pid);
		fputs("--- ", o);
		put_signal(r->arg[0]);
		fputs(" ---\n", o);
		return;
	}
	if (r->kind == TRACE_ENTER) {
		/* An execve that worked does not come back */
		if (l->pid && l->kind == TRACE_ENTER && l->call == EXECVE && busy == r->pid) {
			fputs(") = 0\n", o);
			busy = 0;
		}
		*l = *r;
		count[r->call]++;
		if (count_only || (choice && !chosen[r->call]))
			return;
		unfinished();
		who(r->pid);
		fprintf(o, "%s(", calls[r->call].name);
		put_args(r, NULL);
		busy = r->pid;
		if (r->call == EXIT) {
			fputs(") = ?\n", o);
			busy = 0;
		}
		return;
	}
	if (r->arg[1])
		bad[r->call]++;
	t = 0;
	if (l->pid && l->kind == TRACE_ENTER && l->call == r->call) {
		t = r->time - l->time;
		spent[r->call] += t;
	} else {	/* its start is not known: a new process, or it was lost */
		*l = *r;
		if (l->pid && !count_only && (!choice || chosen[r->call]) && calls[r->call].name[0] == 'f' && r->call == 32) {
			unfinished();
			who(r->pid);
			fputs("new process\n", o);
		}
		return;
	}
	if (count_only || (choice && !chosen[r->call])) {
		l->kind = TRACE_LEAVE;
		return;
	}
	if (busy != r->pid) {
		unfinished();
		who(r->pid);
		fprintf(o, "<... %s resumed> ", calls[r->call].name);
	}
	put_args(l, r);
	busy = 0;
	l->kind = TRACE_LEAVE;
	fputs(") = ", o);
	back = strchr(calls[r->call].takes, '=');
	if (r->arg[1])
		fprintf(o, "-1 (%s)", strerror(r->arg[1]));
	else if (r->call == 9 && r->length == 4)
		fprintf(o, "%ld", (long)word(r->text));
	else if (back)
		fprintf(o, back[1] == 'o' ? "0%lo" : "0x%lx", (unsigned long)r->arg[0]);
	else
		fprintf(o, "%ld", (long)r->arg[0]);
	if (how_long)
		fprintf(o, " <%lu.%06lu>", (unsigned long)(t / 1000000), (unsigned long)(t % 1000000));
	putc('\n', o);
}

static void table(void)
{
	unsigned i, best;

	fputs(" seconds    calls  errors  call\n", o);
	for (;;) {
		best = CALLS;
		for (i = 0; i < CALLS; i++)
			if (count[i] && (best == CALLS || spent[i] > spent[best]))
				best = i;
		if (best == CALLS)
			return;
		i = best;
		fprintf(o, "%4lu.%03lu %7lu %7lu  %s\n", (unsigned long)(spent[i] / 1000000),
			(unsigned long)(spent[i] / 1000 % 1000), (unsigned long)count[i],
			(unsigned long)bad[i], calls[i].name);
		count[i] = 0;
	}
}

static void choose(char *list)
{
	char *w;
	unsigned i;

	if (strncmp(list, "trace=", 6) == 0)
		list += 6;
	choice = 1;
	for (w = strtok(list, ","); w; w = strtok(NULL, ",")) {
		for (i = 0; i < CALLS && strcmp(calls[i].name, w); i++);
		if (i == CALLS) {
			fprintf(stderr, "strace: there is no call %s\n", w);
			exit(1);
		}
		chosen[i] = 1;
	}
}

static const char *why(int e)
{
	return e == EPERM ? "only root can do this" :
		e == EBUSY ? "another strace is running, and there can be only one" :
		e == ESRCH ? "there is no such process" : strerror(e);
}

/* The sshd that carries this session: its pid, or 0. To trace that one gives lines,
   which it has to send, which gives more lines, for ever */
static uint16_t carrier(void)
{
	static struct p_tab_buffer b;
	int fd = open("/dev/proc", O_RDONLY), size, i, up = 16;
	uint16_t at = getpid();
	uint8_t *first = NULL, *want = NULL;

	if (fd == -1)
		return 0;
	if (ioctl(fd, 2, (char *)&size) || size > sizeof(b))
		size = 0;
	while (size && up--) {
		lseek(fd, 0L, SEEK_SET);
		for (i = 0; read(fd, (char *)&b, size) == size; i++) {
			/* The first is init, its own parent */
			if (i == 0)
				first = (uint8_t *)b.p_tab.p_pptr;
			if (b.p_tab.p_status == P_EMPTY ||
				(want ? first + i * size != want : b.p_tab.p_pid != at))
				continue;
			want = (uint8_t *)b.p_tab.p_pptr;
			at = b.p_tab.p_pid;
			break;
		}
		if (!want || at <= 1 || strncmp(b.p_tab.p_name, "sshd", 4) == 0 ||
			strncmp(b.p_tab.p_name, "/bin/ssh", 8) == 0)
			break;
	}
	close(fd);
	return size && at != 1 && at != getpid() ? at : 0;
}

static int usage(void)
{
	fputs("usage: strace [-cfT] [-e call,call] [-o file] command [argument ...]\n"
		"       strace [-cfT] [-e call,call] [-o file] -p pid\n", stderr);
	return 1;
}

int main(int argc, char *argv[])
{
	static struct trace_record r[TRACE_MOST];
	struct trace_start t;
	struct stat s;
	int c, n, i, st, code = 0, begun = 0;
	pid_t pid = 0;

	o = stderr;
	memset(&t, 0, sizeof(t));
	/* What follows the command is for the command */
	while ((c = getopt(argc, argv, "+cfTe:o:p:")) != -1)
		switch (c) {
		case 'c': count_only = 1; break;
		case 'f': many = 1; break;
		case 'T': how_long = 1; break;
		case 'e': choose(optarg); break;
		case 'p': t.pid = atoi(optarg); break;
		case 'o':
			o = fopen(optarg, "w");
			if (!o) {
				perror(optarg);
				return 1;
			}
			fcntl(fileno(o), F_SETFD, FD_CLOEXEC);
			break;
		default: return usage();
		}
	if ((t.pid == 0) == (optind == argc))
		return usage();
	sys = open("/dev/sys", O_RDWR);
	if (sys == -1) {
		perror("/dev/sys");
		return 1;
	}
	fcntl(sys, F_SETFD, FD_CLOEXEC);
	if (t.pid && t.pid == carrier() && (fstat(fileno(o), &s) || !S_ISREG(s.st_mode))) {
		fprintf(stderr, "strace: process %u is the sshd of this session, and would have to send\n"
			"what this shows, again and again. Use -o file\n", t.pid);
		return 1;
	}
	t.follow = many;
	t.tracer = getpid();
	if (t.pid) {
		begun = 1;
		signal(SIGINT, on_signal);
		signal(SIGTERM, on_signal);
		if (ioctl(sys, PICOIOC_TRACE_START, &t)) {
			fprintf(stderr, "strace: process %u: %s\n", t.pid, why(errno));
			return 1;
		}
	} else {
		/* Both of these wait for the other, so that it can not be missed */
		int go[2];
		char b = 0;

		if (pipe(go) || (pid = fork()) == -1) {
			perror("strace");
			return 1;
		}
		if (pid == 0) {
			close(go[0]);
			t.pid = getpid();
			if (ioctl(sys, PICOIOC_TRACE_START, &t)) {
				b = errno;
				write(go[1], &b, 1);
				_exit(1);
			}
			write(go[1], &b, 1);
			close(go[1]);
			execvp(argv[optind], argv + optind);
			fprintf(stderr, "strace: %s: %s\n", argv[optind], strerror(errno));
			_exit(127);
		}
		close(go[1]);
		if (read(go[0], &b, 1) != 1 || b) {
			fprintf(stderr, "strace: %s\n", why(b));
			return 1;
		}
		close(go[0]);
		/* These are for the program, and then it ends */
		signal(SIGINT, SIG_IGN);
		signal(SIGQUIT, SIG_IGN);
	}
	setvbuf(o, malloc(512), _IOFBF, 512);
	while (!stopped) {
		n = ioctl(sys, PICOIOC_TRACE_READ, r);
		if (n == -1 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		for (i = 0; i < n; i++) {
			/* What strace does in the child is not interesting */
			if (!begun && !(r[i].pid == pid && r[i].kind == TRACE_ENTER && r[i].call == EXECVE))
				continue;
			begun = 1;
			show(r + i);
		}
		fflush(o);
	}
	t.pid = 0;
	ioctl(sys, PICOIOC_TRACE_START, &t);
	if (busy)
		fputs(" <unfinished ...>\n", o);
	if (pid && waitpid(pid, &st, 0) == pid) {
		if (WIFSIGNALED(st)) {
			code = 128 + WTERMSIG(st);
			if (!count_only) {
				fputs("+++ killed by ", o);
				put_signal(WTERMSIG(st));
				fputs(" +++\n", o);
			}
		} else {
			code = WEXITSTATUS(st);
			if (!count_only)
				fprintf(o, "+++ exited with %d +++\n", code);
		}
	}
	if (count_only)
		table();
	fclose(o);
	return code;
}
