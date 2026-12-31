/*
 *	selftest: check the commands, shell, C library, kernel and disk.
 *
 *	The same program runs on the PicoCalc, and on a PC by way of
 *	tests/commands.sh. It only touches its own directories in /tmp and
 *	/var/tmp. On the PicoCalc /tmp is in memory and /var/tmp on the card.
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
#ifndef ON_PC
#include <syscalls.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"
#endif

#ifndef DIR_
#define DIR_ "/tmp/selftest"
#endif
#ifndef VAR_
#define VAR_ "/var/tmp/selftest"
#endif
#define LOG VAR_ ".log"	/* there it survives a crash */
#define OUT "zz.out"
#define LIMIT 60		/* seconds for one command */

#ifdef ON_PC
#define sync()			/* it can take minutes there */
#endif

static FILE *logf_;
static int verbose;
static int good, bad;		/* in this group */
static char buf[1024];

static void say(const char *s)
{
	fputs(s, stdout);
	fflush(stdout);
	if (logf_)
		fputs(s, logf_);
}

static void result(const char *name, int ok)
{
	if (ok)
		good++;
	else
		bad++;
	if (!ok || verbose) {
		say(ok ? "ok    " : "FAIL  ");
		say(name);
		say("\n");
	}
}

/* ---- Commands ---- */

struct check {
	const char *cmd;
	const char *want;
};

static const char *const files[][2] = {
	{"pw", "root:x:0:0\nbob:x:10:2\namy:x:9:1\n"},
	{"f", "one old old\ntwo text\nthree abc\nfour\nfive\nsix\n"},
	{"d", "a\na\nb\nc\nc\n"},
	{"sp", "x  y  z\n"},
	{"n", "10\n9\n-5\n"},
	{"mix", "b\nC\nA\n"},
	{"j1", "a 1\nb 2\n"},
	{"j2", "a x\nb y\n"},
	{"c1", "a\nb\n"},
	{"c2", "b\nc\n"},
	{"c3", "a\nb\n"},
	{"so", "apple\nbanana\ncherry\n"},
	{"tabs", "a\tb\n"},
	{"ed.in", "2s/text/two/\nw\nq\n"},
	{"mf", "out: c1\n\tcp c1 out\n"},
	{"makefile", "both: m1 m2\n\techo $? >m3\nm1:\n\techo 1 >m1\nm2: m1\n\tcat m1 >$@\n"},
	{"mac", "define(hi,hello $1)hi(you)\n"},
	{NULL, NULL}
};

static const struct check commands[] = {
	{"tr a-z A-Z <c1", "A\nB\n"},
	{"tr '[a-z]' '[A-Z]' <c1", "A\nB\n"},
	{"tr -d 0-9 <j1", "a \nb \n"},
	{"tr -cd 0-9 <j1", "12"},
	{"tr -s ' ' <sp", "x y z\n"},
	{"echo '1 2.5' | awk '{ print $1 + $2, $2 / 10 }'", "3.5 0.25\n"},
	{"echo a-b | awk -F- '{ print $2 $1; gsub(/[[:alpha:]]/, \"x\"); print }'", "ba\nx-x\n"},
	{"printf '%5.2f|%x|%s\\n' 3.14159 255 ab", " 3.14|ff|ab\n"},
	{"seq 5 | paste -s -d + | bc", "15\n"},
	{"echo '2^64; scale=10; 4*a(1)' | bc -l", "18446744073709551616\n3.1415926532\n"},
	{"seq 9000 >z1; gzip <z1 | gunzip >z2; cmp z1 z2 >/dev/null && echo same", "same\n"},
	{"(echo tty=1; echo '1/3+1/7'; echo 'd(sin(x)^2,x)'; echo 'inv(((1,2),(3,4)))'; echo '20!'; echo 'integral(sin(x),y)') | eigenmath",
		"10/21\n2 cos(x) sin(x)\n((-2,1),(3/2,-1/2))\n2432902008176640000\ny sin(x)\n"},
	{"echo one two three | fold -s -w 8 | tac", "three\none two \n"},
	{"printf 'a\\001\\002hello\\003' | strings", "hello\n"},
	{"printf 'AB\\n' | hd | head -1 | cut -c1-18", "00000000  41 42 0a\n"},
	{"seq 3 | xxd -p | xxd -r -p", "1\n2\n3\n"},
	{"nice -n 3 nice", "3\n"},
	{"(timeout 1 sleep 9; test $? -ne 0 && echo stopped) 2>/dev/null", "stopped\n"},
	{"awk 'BEGIN { x = sqrt(-1); print \"goes on\" }'", "goes on\n"},
	{"awk 'BEGIN { printf \"%.3f %5s|%g\\n\", sqrt(2), \"ab\", 2^40 }'", "1.414    ab|1.09951e+12\n"},
	{"echo a-b | tr - _", "a_b\n"},
	{"cut -d: -f1 pw", "root\nbob\namy\n"},
	{"cut -d : -f 1 <pw", "root\nbob\namy\n"},
	{"cut -d: -f2-3 pw", "x:0\nx:10\nx:9\n"},
	{"cut -d: -f1- pw", "root:x:0:0\nbob:x:10:2\namy:x:9:1\n"},
	{"cut -c1,3 pw", "ro\nbb\nay\n"},
	{"cut -c2-3 pw", "oo\nob\nmy\n"},
	{"uniq d", "a\nb\nc\n"},
	{"uniq <d", "a\nb\nc\n"},
	{"uniq -u d", "b\n"},
	{"uniq -d d", "a\nc\n"},
	{"uniq d o1; cat o1", "a\nb\nc\n"},
	{"sort pw", "amy:x:9:1\nbob:x:10:2\nroot:x:0:0\n"},
	{"sort -n n", "-5\n9\n10\n"},
	{"sort -nr n", "10\n9\n-5\n"},
	{"sort -u d", "a\nb\nc\n"},
	{"sort -f mix", "A\nb\nC\n"},
	{"sort -m c1 c2", "a\nb\nb\nc\n"},
	{"sort -r d | sort -o o2; cat o2", "a\na\nb\nc\nc\n"},
	{"sort -c d; echo $?", "0\n"},
	{"sed 's/old/new/' f | head -1", "one new old\n"},
	{"sed 's/old/new/g' f | head -1", "one new new\n"},
	{"sed /text/d f", "one old old\nthree abc\nfour\nfive\nsix\n"},
	{"sed -n 2,3p f", "two text\nthree abc\n"},
	{"sed '$!d' f", "six\n"},
	{"sed -n -e y/abc/xyz/ -e 3p f", "three xyz\n"},
	{"sed 2q f", "one old old\ntwo text\n"},
	{"sed -n '1s/^\\([a-z]*\\)/[\\1]/p' f", "[one] old old\n"},
	{"sed 's/a/&&/' c1", "aa\nb\n"},
	{"grep -i TEXT f", "two text\n"},
	{"grep -n text f", "2:two text\n"},
	{"grep -v -c text f", "5\n"},
	{"grep -l text f", "f\n"},
	{"grep '^s.x$' f", "six\n"},
	{"grep '^f[a-z]*' f", "four\nfive\n"},
	{"grep -s zz f; echo $?", "1\n"},
	{"fgrep -e old -e text f", "one old old\ntwo text\n"},
	{"grep -E 'o(ne|ld)|x$' f", "one old old\nsix\n"},
	{"grep 'a|b' f; echo $?", "1\n"},
	{"grep -o -e ol -e ld f", "ol\nol\n"},
	{"grep -w -c tex f; grep -c -w text f", "0\n1\n"},
	{"mkdir t; cp c1 c2 t; grep -r c t; rm -r t", "t/c2:c\n"},
	{"grep -A1 -n two f", "2:two text\n3-three abc\n"},
	{"cp f o1; sed -i -e s/old/new/g o1; head -1 o1; rm o1", "one new new\n"},
	{"sed -E 's/(o)(n)/\\2\\1/' f | head -1", "noe old old\n"},
	{"seq 5 | sed -e 'N;2D'", "2\n3\n4\n5\n"},
	{"printf 'a\\tb\\n' | sed -n l", "a\\tb$\n"},
	{"sed 's/a/x/' f | diff f -; echo $?", "3c3\n< three abc\n---\n> three xbc\n1\n"},
	{"diff c1 c1; echo $?", "0\n"},
	{"cp c1 o1; diff -u c1 c2 | patch o1 >/dev/null; cmp o1 c2 && echo same; rm o1", "same\n"},
	{"diff -e c1 c2", "2a\nc\n.\n1d\n"},
	{"mkdir t; cp f t/a.c; cp f t/b; find t -name '*.c'; find t -type f -size 1 | wc -l | tr -d ' '; rm -r t", "t/a.c\n2\n"},
	{"mkdir t; cp f t/a; cp f t/b; find t -type f -exec echo {} + | wc -l | tr -d ' '; find t -delete; ls -d t 2>/dev/null; echo $?", "1\n2\n"},
	{"touch -t 202402291234.56 o1; ls -l o1 | cut -c43-54; rm o1", "Feb 29 12:34\n"},
	{"touch -d 2023-02-29 o1 2>/dev/null; echo $?", "1\n"},
	{"touch -d @86400 o1; touch -r o1 o2; ls -l o2 | cut -c43-51; rm o1 o2", "Jan  2 00\n"},
	{"cp c1 o1; cp c2 o2; mv -n o1 o2; cat o2; rm -v o1 o2", "b\nc\nremoved 'o1'\nremoved 'o2'\n"},
	{"date +%Y | tr 0-9 n", "nnnn\n"},
	/* More than 1 when others calculate */
	{"time sleep 1 2>&1 | grep -c 'real *[1-9]\\.'", "1\n"},
	{"a=`date +%s`; x=`timeout 9 echo hi`; b=`date +%s`; echo $x; expr $b - $a '<' 4", "hi\n1\n"},
	{"dd if=/dev/zero of=o1 bs=512 count=3 2>/dev/null; ls -sh o1; du -h o1 | tr '\\t' ' '; rm o1", " 1.5K o1\n1.5K o1\n"},
	{"head -2 f", "one old old\ntwo text\n"},
	{"tail -n 2 f", "five\nsix\n"},
	{"tail -n +5 f", "five\nsix\n"},
	{"tail -c 3 f", "ix\n"},
	{"cat c1 c2", "a\nb\nb\nc\n"},
	{"echo hi | cat c1 -", "a\nb\nhi\n"},
	{"wc -l f | tr -d ' f'", "6\n"},
	{"wc -c <f | tr -d ' '", "45\n"},
	{"cksum f", "2790172590 45 f\n"},
	{"md5sum f", "457c6a42522a7961fffaa9ec024bf987  f\n"},
	{"sha256sum <c1", "911169ddaaf146aff539f58c26c489af3b892dff0fe283c1c264c65ae5aa59a2  -\n"},
	{"md5sum f c1 >sums; md5sum -c sums; echo x >>c3; md5sum c3 >s3; echo y >>c3; md5sum -c s3; cp c1 c3", "f: OK\nc1: OK\nc3: FAILED\n"},
	{"rev c1", "a\nb\n"},
	{"echo abc | rev", "cba\n"},
	{"join j1 j2", "a 1 x\nb 2 y\n"},
	{"comm -12 c1 c2", "b\n"},
	{"comm -23 c1 c2", "a\n"},
	{"look ban so", "banana\n"},
	{"echo a b | tsort", "a\nb\n"},
	{"cmp c1 c3 >/dev/null; echo $?", "0\n"},
	{"cmp c1 c2 >/dev/null; echo $?", "1\n"},
	{"cmp -s c1 c3 && cmp -s c1 - <c3 && echo same; cmp -s c1 c2; echo $?", "same\n1\n"},
	{"cmp -l c1 c2; cmp -s c1 nofile; echo $?", "1 141 142\n3 142 143\n2\n"},
	{"diff c1 c3; echo $?", "0\n"},
	{"diff c1 c2", "1d0\n< a\n2a2\n> c\n"},
	{"split -3 f; cat xab", "four\nfive\nsix\n"},
	{"od -c c1", "0000000   a  \\n   b  \\n\n0000004\n"},
	{"dd if=f of=dd1 bs=16 2>/dev/null; cmp f dd1 >/dev/null; echo $?", "0\n"},
	{"ed - f3 <ed.in; sed -n 2p f3", "two two\n"},
	{"(echo e c1; echo 1p; echo q) | ed - f3", "a\n"},
	{"m4 mac", "hello you\n"},
	{"make -s -f mf out; cat out", "a\nb\n"},
	{"make -s; cat m2 m3", "1\nm1 m2\n"},
	{"make -r -f mf nosuch >/dev/null 2>&1; echo $?", "1\n"},
	{"echo '2 3+p' | dc", "5\n"},
	{"expr 2 + 3 '*' 4", "14\n"},
	{"expr '(' 2 + 3 ')' '*' 4", "20\n"},
	{"expr 17 % 5", "2\n"},
	{"expr 2 - 3", "-1\n"},
	{"expr abc : '.*'", "3\n"},
	{"expr 3 '<' 4", "1\n"},
	{"seq 3", "1\n2\n3\n"},
	{"seq 3 -1 1", "3\n2\n1\n"},
	{"seq -s , 1 3", "1,2,3\n"},
	{"factor 84 | tr -s ' '", "84: 2 2 3 7\n"},
	{"basename /usr/src/hello.c .c", "hello\n"},
	{"dirname /usr/src/hello.c", "/usr/src\n"},
	{"env -i A=1", "A=1\n"},
	{"cal 2 2028 | sed -n 7p", "27 28 29\n"},
	{"echo hi | tee o4; cat o4", "hi\nhi\n"},
	{"echo ho | tee -a o4 >/dev/null; cat o4", "hi\nho\n"},
	{"xargs echo <c1", "a b\n"},
	{"xargs -n 1 echo <c1", "a\nb\n"},
	{"mkdir dir; cp c1 dir/a; cat dir/a", "a\nb\n"},
	{"mv dir/a dir/b; ls dir", "b\n"},
	{"find dir -type f -print", "dir/b\n"},
	{"find . -name b -exec echo {} \\;", "./dir/b\n"},
	{"tar -cf t.tar dir; tar -tf t.tar", "dir/\ndir/b\n"},
	/* More directories in directories than a program can have open */
	{"mkdir -p t/1/2/3/4/5/6/7/8/9/a/b/c/d/e/f/g; echo x >t/1/2/3/4/5/6/7/8/9/a/b/c/d/e/f/g/z; echo x >t/y; cp -r t u; find u -type f -print",
		"u/1/2/3/4/5/6/7/8/9/a/b/c/d/e/f/g/z\nu/y\n"},
	{"du -s u; du u | grep -c u", "19\tu\n17\n"},
	{"chmod -R 700 u; echo $?; ls -R u | grep -c :", "0\n17\n"},
	{"cp -r u u 2>/dev/null; echo $?; find u/u -type f -print | grep -c u", "1\n2\n"},
	{"tar -cf t2.tar t; rm -r t u; ls -d t u 2>/dev/null; cat t2.tar | tar -x; du -s t; rm -r t", "19\tt\n"},
	{"mkdir -p a_long_name_for_a_directory1/a_long_name_for_a_directory2/a_long_name_for_a_directory3/a_long_name_for_a_directory4; echo x >a_long_name_for_a_directory1/a_long_name_for_a_directory2/a_long_name_for_a_directory3/a_long_name_for_a_directory4/the_file; tar -cf t2.tar a_long*; rm -r a_long*; tar -xf t2.tar; find a_long* -type f -print; rm -r a_long*",
		"a_long_name_for_a_directory1/a_long_name_for_a_directory2/a_long_name_for_a_directory3/a_long_name_for_a_directory4/the_file\n"},
	{"mkdir -p r1/s r2; echo x >r1/s/f; mv r1/s r2/t; cat r2/t/f; ls r2/t/..; rmdir r1; echo $?", "x\nt\n0\n"},
	{"mv r2 r3; ls -ld r3 r3/t | awk '{ print $2 }'; ls r3/t", "3\n2\nf\n"},
	/* Into itself: the second time the path does not show it */
	{"mv r3 r3/t/u 2>/dev/null; echo $?; cd r3/t; mv ../../r3 v 2>/dev/null; echo $?; cd ../..; rm -r r3; echo $?", "1\n1\n0\n"},
	{"cp -v c1 c9; mv -v c9 c8; rm c8", "'c1' -> 'c9'\n'c9' -> 'c8'\n"},
	{"rm dir/b; tar -xf t.tar 2>/dev/null; cat dir/b", "a\nb\n"},
	{"rm dir/b; rmdir dir; ls dir 2>/dev/null", ""},
	{"mkdir d2; mkdir d2/e; echo x >d2/e/f; rm d2 2>/dev/null; ls d2; rm -r d2; ls d2 2>/dev/null; rm -f none", "e\n"},
	{"touch m; chmod 640 m; ls -l m | cut -c1-10", "-rw-r-----\n"},
	{"chmod u+x,g-r m; ls -l m | cut -c1-10", "-rwx------\n"},
	{"ln m m2; rm m; ls m2", "m2\n"},
	{"mkdir d4; touch d4/x; ls -d d4; ls -ld d4 | cut -c1; rm -r d4", "d4\nd\n"},
	{"echo yes >abcdefghijklmnopqrstuvwxyz.txt; ls abc*; cat abcdefghijklmnopqrstuvwxyz.txt; rm abc*", "abcdefghijklmnopqrstuvwxyz.txt\nyes\n"},
	{"sort -k2nr,2 -k1,1 j1", "b 2\na 1\n"},
	{"cut -c1 -s c1 >/dev/null; echo a:b:c | cut -d: -f3,1", "a:c\n"},
	{"echo a b | tr '[:lower:] ' '[:upper:]\\n'", "A\nB\n"},
	{"time true 2>&1 | grep -c '[0-9]\\.[0-9][0-9]$'", "3\n"},
	{"seq 1000 | xargs echo | wc -w | tr -d ' '", "1000\n"},
	{"echo `seq 900` | wc -c | tr -d ' '; /bin/echo `seq 900` | wc -c | tr -d ' '", "3492\n3492\n"},
	{"echo nancy 0x10 3 | awk '{ print $1 + $2 + $3 }'", "3\n"},
	{NULL, NULL}
};

static const struct check shell[] = {
	{"echo `echo one` 'two  2' \"th$X\"ree", "one two  2 three\n"},
	{"for i in 1 2 3; do echo $i; done", "1\n2\n3\n"},
	{"i=0; while test $i -lt 3; do i=`expr $i + 1`; done; echo $i", "3\n"},
	{"case abc in x*) echo x;; a*) echo a;; esac", "a\n"},
	{"if [ -f c1 -a ! -f nofile ]; then echo y; else echo n; fi", "y\n"},
	{"if test -f nofile; then echo y; else echo n; fi", "n\n"},
	{"true && echo y; false || echo z", "y\nz\n"},
	{"(exit 3); echo $?", "3\n"},
	{"cat <<E\nhere\nE\n", "here\n"},
	{"echo a >o5; echo b >>o5; cat <o5", "a\nb\n"},
	{"echo c[123]", "c1 c2 c3\n"},
	{"cat pw | sort | cut -d: -f1 | tail -n 1", "root\n"},
	{"sleep 1 & wait; echo done", "done\n"},
	{"sh -c 'echo $1' x y", "y\n"},
	{"set -- -a 'b c' d; echo $# $1 $2; set -- ; echo $# $1", "3 -a b c\n0\n"},
	{"set -e -- x y; echo $# $1; set z; echo $# $1; false; echo no", "2 x\n1 z\n"},
	{"mkdir w; test -w w && test -x w && test -e w && echo y; chmod 644 c1; test -x c1 || echo n; rmdir w; test -e w || echo n", "y\nn\nn\n"},
	{"sh -c nosuchcommand 2>/dev/null; echo after", "after\n"},
	{NULL, NULL}
};

static int slurp(const char *name)
{
	int fd = open(name, O_RDONLY);
	int n = 0, r;

	buf[0] = 0;
	if (fd == -1)
		return -1;
	while (n < sizeof(buf) - 1 &&
			(r = read(fd, buf + n, sizeof(buf) - 1 - n)) > 0)
		n += r;
	buf[n] = 0;
	close(fd);
	return n;
}

static int spew(const char *name, const char *text)
{
	int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	int n = strlen(text);
	int r;

	if (fd == -1)
		return -1;
	r = write(fd, text, n);
	close(fd);
	return r == n ? 0 : -1;
}

static volatile pid_t victim;
static volatile int late;

static void too_long(int sig)
{
	late = 1;
	if (victim > 0)
		kill(-victim, SIGKILL);
}

static void run_checks(const struct check *c)
{
	int fd, st;

	for (; c->cmd; c++) {
		fflush(stdout);
		late = 0;
		victim = fork();
		if (victim == -1) {
			result(c->cmd, 0);
			say("      cannot fork\n");
			continue;
		}
		if (victim == 0) {
			setpgrp();
			signal(SIGALRM, SIG_DFL);
			close(0);
			open("/dev/null", O_RDONLY);
			fd = open(OUT, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			dup2(fd, 1);
			dup2(fd, 2);
			close(fd);
			if (logf_)
				close(fileno(logf_));
			execl("/bin/sh", "sh", "-c", c->cmd, (char *)NULL);
			_exit(127);
		}
		signal(SIGALRM, too_long);
		alarm(LIMIT);
		while (waitpid(victim, &st, 0) == -1 && errno == EINTR);
		alarm(0);
		slurp(OUT);
		st = !late && !strcmp(buf, c->want);
		result(c->cmd, st);
		if (!st) {
			if (late)
				say("      took too long\n");
			say("    wanted:\n");
			say(c->want);
			say("    got:\n");
			say(buf);
		}
	}
}

/* ---- C library ---- */

static int by_number(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;
	return x < y ? -1 : x > y;
}

static unsigned long seed;

static unsigned int rnd(void)
{
	seed = (seed * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
	return seed >> 8;
}

static int test_malloc(void)
{
	static unsigned char *p[24];
	static int len[24];
	int i, j, n;

	for (i = 0; i < 2000; i++) {
		n = rnd() % 24;
		if (p[n]) {
			for (j = 0; j < len[n]; j++)
				if (p[n][j] != (unsigned char)(n * 7 + 1))
					return 0;
			free(p[n]);
			p[n] = NULL;
		} else {
			len[n] = 1 + rnd() % 300;
			p[n] = malloc(len[n]);
			if (!p[n])
				return 0;
			memset(p[n], n * 7 + 1, len[n]);
		}
	}
	for (i = 0; i < 24; i++) {
		free(p[i]);
		p[i] = NULL;	/* there may be another pass */
	}
	return 1;
}

static void library(void)
{
	static int v[200];
	char *e, s[20];
	int i, n, a = 0, ok;
	double x = 0;
	FILE *f;

	sprintf(buf, "%d %5d|%-5d|%05d %x %lu %c %s %.2s", -1, 42, 42, 42,
		0xBEEF, 4000000000UL, 'c', "str", "cut");
	result("sprintf", !strcmp(buf, "-1    42|42   |00042 beef 4000000000 c str cu"));
	result("sscanf", sscanf("12 abc 7f", "%d %s %x", &i, s, &a) == 3 &&
		i == 12 && !strcmp(s, "abc") && a == 0x7F);
	result("strtol", strtol("-123x", &e, 10) == -123 && *e == 'x' &&
		strtol("0x1F", NULL, 0) == 31);
	strcpy(buf, "a,b;c");
	result("strings", !strcmp(strtok(buf, ",;"), "a") &&
		!strcmp(strtok(NULL, ",;"), "b") &&
		!strcmp(strtok(NULL, ",;"), "c") && !strtok(NULL, ",;") &&
		!strcmp(strstr("a needle", "need"), "needle") &&
		strrchr("a/b/c", '/')[1] == 'c' && strncmp("abc", "abd", 2) == 0);
	for (i = 0; i < 40; i++)
		buf[i] = i;
	memmove(buf + 3, buf, 30);
	for (ok = 1, i = 0; i < 30; i++)
		ok &= buf[i + 3] == i;
	memmove(buf, buf + 3, 30);
	for (i = 0; i < 30; i++)
		ok &= buf[i] == i;
	result("memmove", ok);
	for (i = 0; i < 200; i++)
		v[i] = (int)(rnd() % 1000) - 500;
	qsort(v, 200, sizeof(int), by_number);
	for (ok = 1, i = 1; i < 200; i++)
		ok &= v[i - 1] <= v[i];
	result("qsort", ok);
	result("malloc", test_malloc());
#ifndef ON_PC
	srandom(7);
	for (ok = 1, i = 0, n = 0; i < 1000; i++) {
		long v = random();

		ok &= v >= 0;
		n |= v > 0x40000000L;
	}
	result("random", ok && n);
	strcpy(buf, "/tmp/selfXXXXXX");
	ok = mkdtemp(buf) != NULL && rmdir(buf) == 0;
	result("mkdtemp", ok && !strcmp(getprogname(), "selftest"));
	result("ffs, div, stpcpy", ffs(0) == 0 && ffs(40) == 4 && div(-7, 2).rem == -1 &&
		lldiv(10000000000LL, 3).rem == 1 && stpcpy(buf, "abc") == buf + 3);
#endif
	for (i = 1; i <= 100; i++)
		x += 1.0 / i;
	result("floating point", (long)(x * 1000000) == 5187377L);
	ok = 0;
	f = fopen("lib1", "w");
	if (f) {
		for (i = 0; i < 500; i++)
			fprintf(f, "line %d\n", i);
		ok = fclose(f) == 0;
	}
	f = fopen("lib1", "r");
	if (f) {
		for (i = 0; fgets(buf, sizeof(buf), f); i++)
			ok &= atoi(buf + 5) == i;
		ok &= i == 500;
		fseek(f, 5L, SEEK_SET);
		ok &= fgetc(f) == '0' && fgetc(f) == '\n';
		fclose(f);
	} else
		ok = 0;
	result("files with stdio", ok);
}

/* ---- Kernel ---- */

static volatile unsigned int caught;

static void catch(int sig)
{
	caught++;
}

static int child_status(pid_t pid)
{
	int st;
	pid_t r;

	while ((r = waitpid(pid, &st, 0)) == -1 && errno == EINTR);
	return r == pid ? st : -1;
}

/* Something that goes wrong if a register is lost */
static unsigned long work(unsigned long n)
{
	unsigned long a = 1, b = 2, c = 3, d = 4, e = 5, t;

	while (n--) {
		t = (a << 5) + (a >> 3) + b;
		a = b ^ (c + n);
		b = c + 0x9E3779B9UL;
		c = d ^ (e << 1);
		d = e + t;
		e = t ^ (a >> 7);
#if __SIZEOF_LONG__ > 4
		a &= 0xFFFFFFFFUL; b &= 0xFFFFFFFFUL; c &= 0xFFFFFFFFUL;
		d &= 0xFFFFFFFFUL; e &= 0xFFFFFFFFUL;
#endif
	}
	return (a ^ b ^ c ^ d ^ e) & 0xFFFFFFFFUL;
}

static long now(void);

#ifndef ON_PC
/* How often a program ran from the flash, -1 if it is not there */
static long ran(int sys, const char *name)
{
	struct flash_line l;

	memset(&l, 0, sizeof(l));
	for (l.index = 0; ioctl(sys, PICOIOC_FLASH_LINE, &l) == 0; l.index++)
		if (!strncmp(l.name, name, sizeof(l.name)))
			return l.starts;
	return -1;
}

static int run_ls(int sys, int fast)
{
	pid_t pid = fork();

	if (pid == 0) {
		if (fast && ioctl(sys, PICOIOC_FAST, 0) == -1)
			_exit(9);
		close(1);
		open("/dev/null", O_WRONLY);
		execl("/bin/ls", "ls", "/dev/null", (char *)0);
		_exit(8);
	}
	return pid != -1 && child_status(pid) == 0;
}

/* The command fast. Here only for one start, so that nobody's setting changes */
static void from_memory(void)
{
	int sys = open("/dev/sys", O_RDONLY), ok;
	struct fast_program f;
	long n = ran(sys, "ls");
	pid_t pid;

	fflush(stdout);
	memset(&f, 0, sizeof(f));
	strcpy(f.name, "ls");
	f.what = FAST_ASK;
	if (n == -1 || ioctl(sys, PICOIOC_FAST, &f) != FAST_OFF) {
		say("      fast: not tried, ls is not in the flash or set to fast\n");
		close(sys);
		return;
	}
	ok = run_ls(sys, 0) && ran(sys, "ls") == n + 1;
	ok &= run_ls(sys, 1) && ran(sys, "ls") == n + 1;
	ok &= run_ls(sys, 0) && ran(sys, "ls") == n + 2;
	result("a program from memory and from the flash", ok);

	pid = fork();
	if (pid == 0) {
		if (getuid() == 0)
			setuid(100);
		f.what = FAST_ON;
		ok = ioctl(sys, PICOIOC_FAST, &f) == -1 && errno == EPERM;
		f.what = 77;
		ok &= ioctl(sys, PICOIOC_FAST, &f) == -1 && errno == EINVAL;
		strcpy(f.name, "no such one");
		f.what = FAST_ASK;
		ok &= ioctl(sys, PICOIOC_FAST, &f) == -1 && errno == ENOENT;
		_exit(!ok);
	}
	result("fast on only for root", pid != -1 && child_status(pid) == 0);
	close(sys);
}
#endif

static void kernel(void)
{
	long ms;
	int p[2], i, j, n, st, ok;
	unsigned long want;
	pid_t pid, kid[12];
	time_t t;

	fflush(stdout);
	for (ok = 1, i = 0; ok && i < 50; i++) {
		pid = fork();
		if (pid == 0)
			_exit(i);
		st = pid == -1 ? -1 : child_status(pid);
		ok = st != -1 && WIFEXITED(st) && WEXITSTATUS(st) == i;
	}
	result("50 processes, one after the other", ok);

	/* Far more than a pipe holds, so both sides have to wait */
	ok = 0;
	if (pipe(p) == 0) {
		pid = fork();
		if (pid == 0) {
			close(p[0]);
			for (i = 0; i < 300; i++) {
				memset(buf, i, 100);
				if (write(p[1], buf, 100) != 100)
					_exit(1);
			}
			_exit(0);
		}
		close(p[1]);
		if (pid != -1) {
			long total = 0;
			ok = 1;
			while ((n = read(p[0], buf, 77)) > 0) {
				for (j = 0; j < n; j++, total++)
					ok &= (unsigned char)buf[j] ==
						(unsigned char)(total / 100);
			}
			ok &= total == 30000 && child_status(pid) == 0;
		}
		close(p[0]);
	}
	result("30000 bytes through a pipe", ok);

	/* Two that write at the same time: each write has to arrive in one
	   piece, and nothing may be lost */
	ok = 0;
	if (pipe(p) == 0) {
		for (i = 0; i < 2; i++) {
			kid[i] = fork();
			if (kid[i] == 0) {
				close(p[0]);
				memset(buf, 'a' + i, 100);
				for (j = 0; j < 200; j++)
					if (write(p[1], buf, 100) != 100)
						_exit(1);
				_exit(0);
			}
		}
		close(p[1]);
		if (kid[0] != -1 && kid[1] != -1) {
			long total = 0;
			char first = 0;
			ok = 1;
			while ((n = read(p[0], buf, 100)) > 0) {
				for (j = 0; j < n; j++, total++) {
					if (total % 100 == 0)
						first = buf[j];
					ok &= buf[j] == first;
				}
			}
			ok &= total == 40000;
		}
		close(p[0]);
		for (i = 0; i < 2; i++)
			if (kid[i] == -1 || child_status(kid[i]) != 0)
				ok = 0;
	}
	result("two programs write into one pipe", ok);

	/* It said "done" before, until the pipe was full */
	ok = 0;
	if (pipe(p) == 0) {
		signal(SIGPIPE, SIG_IGN);
		close(p[0]);
		errno = 0;
		ok = write(p[1], "x", 1) == -1 && errno == EPIPE;
		close(p[1]);
		signal(SIGPIPE, SIG_DFL);
	}
	result("a pipe that nobody reads: EPIPE", ok);

	/* Both ways slept for ever: the one that waits in open() was not woken.
	   i 0: the reader is first, 1: the writer is */
	signal(SIGALRM, too_long);
	unlink("/tmp/self.fifo");
	for (ok = mkfifo("/tmp/self.fifo", 0600) == 0, i = 0; ok && i < 2; i++) {
		pid = fork();
		if (pid == 0) {
			alarm(4);
			if (i == 0)
				usleep(200000L);
			j = open("/tmp/self.fifo", O_WRONLY);
			_exit(j == -1 || write(j, "hello", 5) != 5);
		}
		alarm(4);
		if (i == 1)
			usleep(200000L);
		j = open("/tmp/self.fifo", O_RDONLY);
		ok = pid != -1 && j != -1 && read(j, buf, 10) == 5
			&& memcmp(buf, "hello", 5) == 0 && read(j, buf, 10) == 0;
		alarm(0);
		if (j != -1)
			close(j);
		if (pid != -1 && child_status(pid) != 0)
			ok = 0;
	}
	/* Nobody reads: at once with O_NDELAY */
	alarm(4);
	errno = 0;
	j = open("/tmp/self.fifo", O_WRONLY | O_NDELAY);
	ok &= j == -1 && errno == ENXIO;
	if (j != -1)
		close(j);
	alarm(0);
	unlink("/tmp/self.fifo");
	result("a named pipe", ok);

	/* This one used to sleep for ever */
	signal(SIGALRM, too_long);
	alarm(3);
	ok = usleep(20000L) == 0;
	alarm(0);
	result("a short sleep", ok);

#ifndef ON_PC
	/* Together these are bigger than the memory. Only on the large image. */
	if (access("/usr/lib/bigtest", 1) == 0) {
		for (i = 0; i < 3; i++) {
			kid[i] = fork();
			if (kid[i] == 0) {
				execl("/usr/lib/bigtest", "bigtest", NULL);
				_exit(99);
			}
		}
		for (ok = 1, i = 0; i < 3; i++)
			if (kid[i] == -1 || child_status(kid[i]) != 0)
				ok = 0;
		result("3 programs of 200 kB", ok);
	}
#endif

#ifndef ON_PC
	/* open() did not look at who asks, for a file that was there already */
	st = -1;
	i = open("/tmp/self.key", O_WRONLY | O_CREAT | O_TRUNC, 0600);
	j = open("/tmp/self.all", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (i != -1 && j != -1 && getuid() == 0) {
		pid = fork();
		if (pid == 0) {
			if (setuid(100))
				_exit(9);
			_exit((open("/tmp/self.key", O_RDONLY) != -1) |
				(open("/tmp/self.key", O_WRONLY) != -1) << 1 |
				(open("/tmp/self.all", O_RDWR) != -1) << 2 |
				(open("/tmp/self.all", O_RDONLY) == -1) << 3);
		}
		st = pid == -1 ? -1 : child_status(pid);
		result("a file of root's is closed to others", st == 0);
	}
	close(i);
	close(j);
	unlink("/tmp/self.key");
	unlink("/tmp/self.all");
#endif

	signal(SIGUSR1, catch);
	caught = 0;
	kill(getpid(), SIGUSR1);
	result("signal to itself", caught == 1);
	/* The kernel gave back only half of the address */
	signal(SIGUSR1, catch);
	result("signal() tells the old handler", signal(SIGUSR1, SIG_DFL) == catch);

	/* It never makes a system call, so it has to be interrupted */
	pid = fork();
	if (pid == 0) {
		signal(SIGINT, SIG_DFL);
		for (;;)
			caught++;
	}
	sleep(1);
	if (pid != -1)
		kill(pid, SIGINT);
	st = pid == -1 ? -1 : child_status(pid);
	result("Ctrl-C signal stops a busy program",
		st != -1 && WIFSIGNALED(st) && WTERMSIG(st) == SIGINT);

	/* What kill sends, to one that sleeps */
	pid = fork();
	if (pid == 0) {
		signal(SIGTERM, SIG_DFL);
		for (;;)	/* the end of an ssh window wakes it */
			pause();
	}
	sleep(1);
	if (pid != -1)
		kill(pid, SIGTERM);
	st = pid == -1 ? -1 : child_status(pid);
	result("kill ends a program that sleeps",
		st != -1 && WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM);

	/* Its place still had the number of the group */
	pid = fork();
	if (pid == 0) {
		setpgrp();
		_exit(0);
	}
	st = pid == -1 ? -1 : child_status(pid);
	result("kill finds nobody in a group that has ended",
		st == 0 && kill(-pid, SIGTERM) == -1 && errno == ESRCH);

#ifndef ON_PC
	/* More than fit in a signed byte, 12 each. The logins need some too */
	fflush(stdout);
	for (i = 0; i < 11; i++) {
		kid[i] = fork();
		if (kid[i] == 0) {
			int h[12];
			char c;

			for (ok = 1, j = 0; j < 12; j++)
				ok &= (h[j] = open("pw", O_RDONLY)) != -1;
			sleep(2);
			for (j = 0; j < 12; j++)
				ok &= read(h[j], &c, 1) == 1 && c == 'r' && close(h[j]) == 0;
			_exit(!ok);
		}
	}
	for (ok = 1, i = 0; i < 11; i++)
		ok &= kid[i] != -1 && child_status(kid[i]) == 0;
	result("132 open files", ok);
#endif

	signal(SIGALRM, catch);
	caught = 0;
	t = time(NULL);
	ms = now();
	alarm(2);
	pause();
	ms = now() - ms;
	t = time(NULL) - t;
	result("alarm after 2 seconds", caught == 1 && t >= 1 && t <= 4);
	result("clock in tenths of a second", ms >= 1800 && ms <= 2500);
#ifndef ON_PC
	/* A child that ends and SIGCONT are nothing to us, so we sleep on */
	signal(SIGCHLD, SIG_DFL);
	pid = fork();
	if (pid == 0) {
		usleep(400000);
		kill(getppid(), SIGCONT);
		_exit(0);
	}
	ms = now();
	i = sleep(2);
	ms = now() - ms;
	result("sleep goes on when a child ends", pid != -1 && i == 0 && ms >= 1800);
	if (pid != -1)
		child_status(pid);

	/* What ps and top show */
	pid = fork();
	if (pid == 0) {
		struct process_line l;
		int sys = open("/dev/sys", O_RDONLY);

		l.pid = getpid();
		ok = ioctl(sys, PICOIOC_PROCESS, &l) == 0 && l.length && l.data &&
			strstr(l.text, "selftest") != NULL;
		l.pid = getppid();
		ok &= ioctl(sys, PICOIOC_PROCESS, &l) == 0 && l.length;
		if (getuid() == 0) {	/* The parent stays root's */
			setuid(100);
			ok &= ioctl(sys, PICOIOC_PROCESS, &l) == 0 && !l.length && l.data;
		}
		l.pid = 0;
		ok &= ioctl(sys, PICOIOC_PROCESS, &l) == 0 && l.data > 64 && l.data < 520;
		_exit(!ok);
	}
	result("the arguments of programs, only of one's own",
		pid != -1 && child_status(pid) == 0);

	/* Only root may give the memory of the network away, or start it */
	pid = fork();
	if (pid == 0) {
		int sys = open("/dev/sys", O_RDONLY);

		if (getuid() == 0)
			setuid(100);
		ok = ioctl(sys, PICOIOC_WIFI_GIVE, 0) == -1 && (errno == EPERM || errno == ENODEV);
		ok &= ioctl(sys, PICOIOC_WIFI_START, 0) == -1 && (errno == EPERM || errno == ENODEV);
		_exit(!ok);
	}
	result("Wi-Fi only for root", pid != -1 && child_status(pid) == 0);
	from_memory();
#endif
	alarm(47);
	i = alarm(0);
	result("time left of an alarm", i == 46 || i == 47);

	/* Busy programs that take turns must not disturb each other */
	want = work(400000UL);
	fflush(stdout);
	for (i = 0; i < 3; i++) {
		kid[i] = fork();
		if (kid[i] == 0) {
			for (j = 0; j < 4; j++)
				if (work(400000UL) != want)
					_exit(1);
			_exit(0);
		}
	}
	for (ok = 1, i = 0; i < 3; i++)
		ok &= kid[i] != -1 && child_status(kid[i]) == 0;
	result("3 busy programs at once", ok);
}

/* ---- Swap ---- */

/* Together more than the memory of the PicoCalc, so they have to take turns in
   it. Each has its own data, and looks if that is still right. */
#define KIDS 7
#define PIECES 20
#define PIECE 4000

static int big_program(int me)
{
	unsigned char *p[PIECES];
	int i, j, turn;

	for (i = 0; i < PIECES; i++)
		if ((p[i] = malloc(PIECE)) == NULL)
			return 2;
	for (turn = 0; turn < 6; turn++) {
		seed = me * 100 + turn;
		for (i = 0; i < PIECES; i++)
			for (j = 0; j < PIECE; j++)
				p[i][j] = rnd();
		if (turn & 1)
			usleep(100000L);	/* the others get longer */
		seed = me * 100 + turn;
		for (i = 0; i < PIECES; i++)
			for (j = 0; j < PIECE; j++)
				if (p[i][j] != (unsigned char)rnd())
					return 1;
	}
	return 0;
}

static void swap(void)
{
	pid_t kid[KIDS];
	int i, st, wrong = 0, small = 0;
	long ms = now();
	char line[60];

#ifndef ON_PC
	static struct {
		struct _uzisysinfoblk i;
		char more[128];
	} u;
	_uname(&u.i, sizeof(u));
	if (u.i.swapk == 0) {
		say("      no swap here\n");
		return;
	}
#endif
	fflush(stdout);
	for (i = 0; i < KIDS; i++)
		if ((kid[i] = fork()) == 0)
			_exit(big_program(i + 1));
	for (i = 0; i < KIDS; i++) {
		st = kid[i] == -1 ? 2 << 8 : child_status(kid[i]);
		if (st == 2 << 8)
			small++;
		else if (st != 0)
			wrong++;
	}
	result("room for 7 big programs", small == 0);
	result("their data stays right", wrong == 0);
	sprintf(line, "      7 programs of 110 kB took %ld ms\n", now() - ms);
	say(line);
}

/* ---- Crashes ---- */

#ifndef ON_PC
static void crash_here(int how)
{
	volatile unsigned long *nowhere = (unsigned long *)0x60000000UL;

	switch (how) {
	case 0:
		*nowhere = 1;
		break;
	case 1:
		caught = *nowhere;
		break;
	case 2:
		((void (*)(void))0xF0000001UL)();
		break;
	case 3:
		asm volatile("udf #0");
		break;
	case 4:
		asm volatile("mov sp, %0\npush {r0}" :: "r"(0xF0000000UL));
		break;
	}
	sleep(1);
	_exit(0);
}
#endif

/* Only when asked for: a kernel that can't do this stops */
static void crash(void)
{
#ifndef ON_PC
	static const char *const how[] = {
		"write to nowhere", "read from nowhere", "jump to nowhere",
		"bad instruction", "bad stack pointer", NULL
	};
	int i, st;
	pid_t pid;

	for (i = 0; how[i]; i++) {
		fflush(stdout);
		pid = fork();
		if (pid == 0)
			crash_here(i);
		st = pid == -1 ? -1 : child_status(pid);
		result(how[i], st != -1 && WIFSIGNALED(st) && WTERMSIG(st) == SIGSEGV);
	}
#endif
}

/* ---- Programs that start programs without end ---- */

#ifndef ON_PC
/* How many programs can be started, until there is no place for more */
static int places(void)
{
	pid_t kid[100];
	int n, i, why;

	fflush(stdout);
	for (n = 0; n < 100; n++) {
		kid[n] = fork();
		if (kid[n] == 0) {
			signal(SIGTERM, SIG_DFL);
			alarm(60);	/* if selftest gets killed */
			for (;;)
				pause();
		}
		if (kid[n] == -1)
			break;
	}
	why = errno;
	for (i = 0; i < n; i++)
		kill(kid[i], SIGKILL);
	for (i = 0; i < n; i++)
		child_status(kid[i]);
	errno = why;
	return n;
}

/* Each one starts as many as it can, and they do so too. They end by themselves */
static void multiply(time_t end)
{
	while (time(NULL) < end)
		if (fork() == -1)
			usleep(50000L);
	_exit(0);
}

/* Stop all of a group. New ones may start while the others are stopped */
static int stop_group(pid_t pid)
{
	int i;

	for (i = 0; i < 100 && kill(-pid, SIGKILL) == 0; i++) {
		while (waitpid(-1, NULL, WNOHANG) > 0);
		usleep(100000L);
	}
	while (waitpid(-1, NULL, WNOHANG) > 0);
	return i < 100;
}

/* What was left behind belongs to init now, which needs a moment */
static int all_back(int before)
{
	int i, n = 0;

	for (i = 0; i < 10 && (n = places()) < before; i++)
		sleep(1);
	return n >= before;
}
#endif

/* Only when asked for: for some seconds nobody else can start anything */
static void runaway(void)
{
#ifndef ON_PC
	char line[80];
	pid_t pid;
	int n, ok, stop;

	n = places();
	sprintf(line, "      %d programs more, then: %s\n", n, strerror(errno));
	say(line);
	result("room for programs", n > 5 && n < 100);
	result("all places are free again", all_back(n));

	if (geteuid() == 0) {
		pid = fork();
		if (pid == 0) {
			setpgrp();
			setgid(100);
			if (setuid(100))
				_exit(1);
			multiply(time(NULL) + 15);
		}
		sleep(4);
		ok = pid != -1 && system("echo here | cat >alive") == 0 &&
			system("test -s alive") == 0;
		result("a user takes all places, root can go on", ok);
		result("stop the programs of the user", pid != -1 && stop_group(pid));
		result("all places are free after that", all_back(n));
	} else
		say("      not root: what a user can not take is not tried\n");

	/* A shell script that runs itself, twice */
	unlink("stop");
	stop = open("stop.new", O_WRONLY | O_CREAT, 0600);
	close(stop);
	spew("run", "test -f stop && exit\nsh ./run &\nsh ./run &\nwait\n");
	pid = fork();
	if (pid == 0) {
		setpgrp();
		close(2);
		open("/dev/null", O_WRONLY);
		execl("/bin/sh", "sh", "./run", NULL);
		_exit(1);
	}
	sleep(8);
	ok = fork();			/* are they really everywhere? */
	stop = errno;
	if (ok == 0)
		_exit(0);
	if (ok != -1)
		child_status(ok);
	sprintf(line, "      starting one more: %s\n", ok == -1 ? strerror(stop) : "works");
	say(line);
	result("shells that start shells take all places", ok == -1);
	/* There may be no place for an open file */
	rename("stop.new", "stop");
	result("stop the shells", pid != -1 && stop_group(pid));
	result("all places are free after the shells", all_back(n));
	result("a shell works again", system("test -f stop") == 0);
#endif
}

/* ---- Memory protection ---- */

#ifndef ON_PC
#define KERNEL_CODE	0x20000100UL
#define KERNEL_DATA	0x20070000UL	/* the screens, the network */
#define OTHERS		0x20060000UL	/* where other programs are, never this small one */
#define FLASH		0x10000000UL
#define DEVICE		0x40000000UL
#define TIMER		0x400B0000UL
#define MPU		0xE000ED94UL

static const struct {
	const char *name;
	char how;
	unsigned long where;
} breaks[] = {
	/* The reads come first: if one works the writes are not tried */
	{"read the kernel's code", 'r', KERNEL_CODE},
	{"read the kernel's data", 'r', KERNEL_DATA},
	{"read another program", 'r', OTHERS},
	{"read a device", 'r', TIMER},
	{"write the kernel's code", 'w', KERNEL_CODE},
	{"write the kernel's data", 'w', KERNEL_DATA},
	{"write another program", 'w', OTHERS},
	{"write half over its end", 'h', 0},
	{"write the flash", 'w', FLASH},
	{"write a device", 'w', DEVICE},
	{"switch the protection off", 'w', MPU},
	{"run the kernel's code", 'x', KERNEL_CODE + 1},
	{"take the kernel's rights", 'c', KERNEL_DATA},
	{"stack in the kernel", 's', KERNEL_DATA},
	{"system call from there", 'v', KERNEL_DATA},
	{"wait for the timer there", 't', KERNEL_DATA},
	{"end a signal that never was", 'e', KERNEL_DATA},
	{"use the FPU", 'f', 0},
	{"use more stack than it has", 'm', 0},
	{"system call with a full stack", 'n', 0},
	{NULL, 0, 0}
};

extern char __bss_end[];

static void break_out(char how, unsigned long where)
{
	volatile unsigned long *p = (unsigned long *)where;
	static volatile unsigned long got;
	char *top;

	switch (how) {
	case 'r':
		got = *p;
		_exit((int)(got & 1));
	case 'w':
		*p = *p;
		*p = 0;
		_exit(0);
	case 'h':
		/* Up from here, to the end of its memory */
		for (top = (char *)&p + 2;; top += 4)
			*(volatile unsigned long *)top = 0;
	case 'x':
		((void (*)(void))where)();
		_exit(0);
	case 'c':
		asm volatile("msr control, %0\nisb" :: "r"(0));
		*p = 0;
		_exit(0);
	case 's':
		asm volatile("mov sp, %0\npush {r0-r7}" :: "r"(where));
		break;
	case 'v':
		asm volatile("mov sp, %0\nsvc #18" :: "r"(where));
		break;
	case 't':
		asm volatile("mov sp, %0\nb ." :: "r"(where));
		break;
	case 'e':
		asm volatile("mov sp, %0\nsvc #0xfe" :: "r"(where));
		break;
	case 'm':
		/* Down through its 4 KB and a little on */
		asm volatile("sub sp, sp, %0\nstr r0, [sp]\nadd sp, sp, %0" :: "r"(4400) : "memory");
		_exit(0);
	case 'n':
		/* Its stack starts at __bss_end. No room for what the processor saves */
		asm volatile("mov sp, %0\nsvc #18" :: "r"(((unsigned long)__bss_end + 15) & ~7UL));
		break;
	case 'f':
		asm volatile(".inst.w 0xeef70a00");	/* vmov.f32 s1, #1 */
		_exit(0);
	}
	for (;;);
}
#endif

#ifndef ON_PC
#define CALLS 84		/* four more than there are */

/* The number of a system call is in its instruction: one function for each */
extern const char all_calls[];
asm(".text\n.align 2\n.thumb_func\nall_calls:\n"
    ".set nr, 0\n.rept 84\nsvc #nr\nbx lr\n.set nr, nr + 1\n.endr\n");

static int raw_errno;

static long raw(int n, unsigned long a, unsigned long b, unsigned long c, unsigned long d)
{
	unsigned long long (*call)(unsigned long, unsigned long, unsigned long, unsigned long);
	unsigned long long r;

	call = (void *)(((unsigned long)all_calls | 1) + 4 * n);
	r = call(a, b, c, d);
	raw_errno = r >> 32;
	return (long)r;
}

/* Where our memory ends */
static unsigned long memory_end(int null)
{
	unsigned long p = (unsigned long)sbrk(0);

	while (raw(8, null, p, 1, 0) == 1)
		p += 4;
	return p;
}

/* What a system call does with addresses that are not ours. A kernel that takes
   one of them stops here, with a panic */
static void bad_addresses(void)
{
	/* _exit, sync, _fork, _pause, _alarm, kill, uadmin. And sched_yield: it has
	   no addresses, and lets each program that calculates run for half a second */
	static const char left_out[] = "\001\014\041\046\047\050\072\077";
	unsigned long bad[10], end, v;
	int null = open("/dev/null", O_RDWR), zero = open("/dev/zero", O_RDONLY);
	int i, n, st, ok, own;
	char name[12];
	pid_t pid;

	end = memory_end(null);
	ok = raw(1, 0x79787776UL, 0, 0, 0) == -1 && raw_errno == EFAULT;
	ok &= raw(1, end, 0, 0, 0) == -1 && raw_errno == EFAULT;
	ok &= raw(8, null, end + 4096, 1, 0) == -1 && raw_errno == EFAULT;
	result("names and data beyond its end", ok);
	ok = raw(15, (unsigned long)".", end - 4, 0, 0) == -1 && raw_errno == EFAULT;
	ok &= raw(16, null, end - 4, 0, 0) == -1 && raw_errno == EFAULT;
	ok &= raw(7, zero, end - 4, 100, 0) == 4 && raw(8, null, end - 4, 100, 0) == 4;
	result("data half over its end", ok);

	i = 0;
	bad[i++] = 0;
	bad[i++] = 4;
	bad[i++] = KERNEL_CODE;
	bad[i++] = KERNEL_DATA;
	bad[i++] = end - 4;
	bad[i++] = end;
	bad[i++] = DEVICE;
	bad[i++] = 0x79787776UL;
	bad[i++] = 0xFFFFFFFCUL;
	bad[i++] = FLASH;
	for (ok = 1, n = 0; n < CALLS; n++) {
		if (strchr(left_out, n + 1))
			continue;
		sprintf(name, "bad%d", n);
		own = open(name, O_RDWR | O_CREAT, 0666);
		fflush(stdout);
		pid = fork();
		if (pid == 0) {
			alarm(10);
			/* Not as root: some of them would work */
			if (geteuid() == 0 && (chown(name, 100, 100) || setgid(100) || setuid(100)))
				_exit(1);
			dup2(null, 0);
			for (i = 0; i < 10; i++) {
				v = bad[i];
				raw(n, v, v, v, v);
				raw(n, own, v, v, v);
				raw(n, own, v, 16, v);
				raw(n, (unsigned long)name, v, 16, 0);
				raw(n, (unsigned long)name, (unsigned long)name, v, v);
			}
			_exit(0);
		}
		/* It may well end with a signal, but not hang */
		st = pid == -1 ? -1 : child_status(pid);
		if (st == -1 || (WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM) ||
				(WIFEXITED(st) && WEXITSTATUS(st))) {
			sprintf(buf, "      system call %d: status %x\n", n, st);
			say(buf);
			ok = 0;
		}
		close(own);
		unlink(name);
	}
	result("bad addresses for every system call", ok);
	close(null);
	close(zero);
}
#endif

static void protect(void)
{
#ifndef ON_PC
	int i, st, open_door = 0;
	pid_t pid;

	for (i = 0; breaks[i].name; i++) {
		if (open_door && breaks[i].how != 'r') {
			say("      this kernel does not protect itself: the rest is not tried\n");
			return;
		}
		fflush(stdout);
		pid = fork();
		if (pid == 0) {
			alarm(5);
			break_out(breaks[i].how, breaks[i].where);
		}
		st = pid == -1 ? -1 : child_status(pid);
		st = st != -1 && WIFSIGNALED(st) && WTERMSIG(st) == SIGSEGV;
		if (!st)
			open_door = 1;
		result(breaks[i].name, st);
	}
	if (!open_door)
		bad_addresses();
#endif
}

/* ---- Disk ---- */

#define BLOCKS 2048		/* of 512 bytes: more than the cache holds */

static void fill(int block, int gen)
{
	int i;

	seed = block * 7919UL + gen * 104729UL + 1;
	for (i = 0; i < 512; i++)
		buf[i] = rnd();
}

static int same(int fd, int block, int gen)
{
	static char in[512];

	fill(block, gen);
	return read(fd, in, 512) == 512 && !memcmp(in, buf, 512);
}

static void speed(const char *what, long ms)
{
	char s[60];

	if (ms > 0) {
		sprintf(s, "      %s %ld KB/s\n", what, BLOCKS * 500L / ms);
		say(s);
	}
}

static long now(void)
{
	struct timespec t;

	if (clock_gettime(CLOCK_MONOTONIC, &t))
		return 0;
	return (long)(t.tv_sec % 100000L) * 1000 + t.tv_nsec / 1000000L;
}

static void try_disk(void)
{
	static unsigned char gen[BLOCKS];
	int fd, i, b, ok;
	long t;
	struct stat st;
	DIR *d;

	memset(gen, 0, sizeof(gen));
	fd = open("disk1", O_RDWR | O_CREAT | O_TRUNC, 0644);
	ok = fd != -1;
	t = now();
	for (i = 0; ok && i < BLOCKS; i++) {
		fill(i, 0);
		ok = write(fd, buf, 512) == 512;
	}
	sync();
	speed("write", now() - t);
	result("write 1 MB", ok);
	t = now();
	ok = ok && lseek(fd, 0L, SEEK_SET) == 0;
	for (i = 0; ok && i < BLOCKS; i++)
		ok = same(fd, i, 0);
	speed("read ", now() - t);
	result("read it back", ok);
	for (i = 0; ok && i < 300; i++) {
		seed = i * 31337UL + 5;
		rnd();
		b = rnd() % BLOCKS;
		ok = lseek(fd, b * 512L, SEEK_SET) == b * 512L;
		if (i & 1) {
			fill(b, ++gen[b]);
			ok = ok && write(fd, buf, 512) == 512;
		} else
			ok = ok && same(fd, b, gen[b]);
	}
	sync();
	ok = ok && lseek(fd, 0L, SEEK_SET) == 0;
	for (i = 0; ok && i < BLOCKS; i++)
		ok = same(fd, i, gen[i]);
	result("change it here and there", ok);
	if (fd != -1)
		close(fd);

	ok = stat("disk1", &st) == 0 && st.st_size == BLOCKS * 512L;
	ok = ok && rename("disk1", "disk2") == 0 && access("disk1", 0) == -1;
	ok = ok && link("disk2", "disk3") == 0 && unlink("disk2") == 0 &&
		stat("disk3", &st) == 0 && st.st_nlink == 1;
	ok = ok && unlink("disk3") == 0 && access("disk3", 0) == -1;
	result("size, rename, link and remove", ok);

	ok = mkdir("many", 0755) == 0;
	for (i = 0; ok && i < 60; i++) {
		sprintf(buf, "many/file%d", i);
		ok = spew(buf, buf) == 0;
	}
	b = 0;
	d = opendir("many");
	if (d) {
		while (readdir(d))
			b++;
		closedir(d);
	}
	ok = ok && b == 62;
	for (i = 0; ok && i < 60; i++) {
		char name[20];
		sprintf(name, "many/file%d", i);
		ok = slurp(name) == strlen(name) && !strcmp(name, buf) &&
			unlink(name) == 0;
	}
	ok = ok && rmdir("many") == 0;
	result("60 files in a directory", ok);
}

static void disk(void)
{
	if (chdir(VAR_) == 0) {
		try_disk();
		if (chdir(DIR_) == 0)
			return;
	}
	result("change directory", 0);
}

static void tmp(void)
{
	struct stat a, b;

	if (stat(DIR_, &a) || stat(VAR_, &b) || a.st_dev == b.st_dev)
		say("      /tmp is not a disk of its own here\n");
	else
		try_disk();
}

/* ---- */

/* Remove what is in a directory, and what is in the directories there */
static void empty(const char *dir, int depth)
{
	DIR *d;
	struct dirent *e;
	char name[80];
	int again = 1;

	while (again) {
		again = 0;
		d = opendir(dir);
		if (!d)
			return;
		while (!again && (e = readdir(d)) != NULL) {
			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
				continue;
			if (strlen(dir) + strlen(e->d_name) + 2 > sizeof(name))
				continue;
			sprintf(name, "%s/%s", dir, e->d_name);
			if (unlink(name) == 0)
				again = 1;
			else if (depth) {
				empty(name, depth - 1);
				again = rmdir(name) == 0;
			}
		}
		closedir(d);
	}
}

static void run_commands(void)
{
	run_checks(commands);
}

static void run_shell(void)
{
	run_checks(shell);
}

/* ---- Doubles, on the coprocessor of the Pico 2 (Library/libs/dcp_armm0.S) ---- */

#ifdef __ARM_ARCH_8M_MAIN__
#define PAIR(n) extern double __aeabi_##n(double, double); extern double __soft_##n(double, double);
#define TEST(n) extern int __aeabi_##n(double, double); extern int __soft_##n(double, double);
PAIR(dadd) PAIR(dsub) PAIR(drsub) PAIR(dmul) PAIR(ddiv)
TEST(dcmpeq) TEST(dcmplt) TEST(dcmple) TEST(dcmpge) TEST(dcmpgt)
extern double __aeabi_i2d(int), __soft_i2d(int), __aeabi_ui2d(unsigned), __soft_ui2d(unsigned);

typedef union {
	double d;
	unsigned long w[2];	/* the low one is first */
} number;

static unsigned long next_random(void)
{
	static unsigned long x = 2463534242UL;

	x ^= x << 13;
	x ^= x >> 17;
	return x ^= x << 5;
}

/* All sorts, and more often than by chance those that are special */
static double some_number(double other)
{
	static const unsigned long high[] = {
		0, 1, 0x000FFFFF, 0x00100000, 0x03F00000, 0x04000000, 0x1FF00000, 0x20000000,
		0x3FE00000, 0x3FF00000, 0x3FEFFFFF, 0x40000000, 0x43300000, 0x5FF00000,
		0x60000000, 0x7FE00000, 0x7FEFFFFF, 0x7FF00000, 0x7FF80000
	};
	number n, o;
	unsigned long r = next_random();

	n.w[0] = next_random();
	n.w[1] = next_random();
	o.d = other;
	switch (r >> 28) {
	case 0: case 1: case 2:	/* a special one, and what is near to it */
		n.w[1] = high[(r & 0xFFFF) % (sizeof(high) / sizeof(high[0]))] | (r << 8 & 0x80000000UL);
		n.w[0] = r & 0x10000 ? 0 : r & 0x20000 ? 1 : 0xFFFFFFFFUL;
		break;
	case 3: case 4:		/* few digits: exact results, and halves to round */
		n.w[0] = 0;
		n.w[1] = 0x3F000000UL + (r & 0x01FFE000UL);
		break;
	case 5: case 6:		/* about as large as the other one */
		n.w[1] = (n.w[1] & 0x800FFFFFUL) | (((o.w[1] >> 20) + (r & 3) - 1) & 0x7FF) << 20;
		break;
	case 7:			/* nearly the same */
		n = o;
		n.w[0] ^= r & 7;
		n.w[1] ^= r << 8 & 0x80000000UL;
		break;
	case 8: case 9: case 10: case 11:	/* of an everyday size */
		n.w[1] = (n.w[1] & 0x81FFFFFFUL) | 0x3E000000UL | (r & 0x40000000UL);
		break;
	}
	return n.d;
}

static int same_number(double x, double y)
{
	number a, b;

	a.d = x;
	b.d = y;
	if (a.w[0] == b.w[0] && a.w[1] == b.w[1])
		return 1;
	/* What is no number can look different */
	return (a.w[1] << 1 | !!a.w[0]) > 0xFFE00000UL && (b.w[1] << 1 | !!b.w[0]) > 0xFFE00000UL;
}

static void show_pair(const char *name, double x, double y)
{
	number a, b;
	char line[80];

	a.d = x;
	b.d = y;
	sprintf(line, "      %s %08lx%08lx %08lx%08lx\n", name, a.w[1], a.w[0], b.w[1], b.w[0]);
	say(line);
}

static const struct {
	const char *name;
	double (*fast)(double, double), (*slow)(double, double);
} sums[] = {
	{"add", __aeabi_dadd, __soft_dadd}, {"subtract", __aeabi_dsub, __soft_dsub},
	{"subtract from", __aeabi_drsub, __soft_drsub},
	{"multiply", __aeabi_dmul, __soft_dmul}, {"divide", __aeabi_ddiv, __soft_ddiv}
};
static const struct {
	const char *name;
	int (*fast)(double, double), (*slow)(double, double);
} tests[] = {
	{"equal", __aeabi_dcmpeq, __soft_dcmpeq}, {"less", __aeabi_dcmplt, __soft_dcmplt},
	{"less or equal", __aeabi_dcmple, __soft_dcmple},
	{"greater or equal", __aeabi_dcmpge, __soft_dcmpge}, {"greater", __aeabi_dcmpgt, __soft_dcmpgt}
};

/* One result needs all those before it */
#define CHAIN(add, mul, div, from) \
	double x = seed, y = 1.0 / 3; \
	number a, b; \
	while (n--) { \
		x = add(mul(x, 1.000001), y); \
		y = div(from(x, 3.7), add(mul(y, y), 1.5)); \
		if (x > 1e6 || x < -1e6) \
			x = seed; \
	} \
	a.d = x; \
	b.d = y; \
	return a.w[0] ^ a.w[1] ^ b.w[0] ^ b.w[1];

static unsigned long fast_chain(double seed, long n)
{
	CHAIN(__aeabi_dadd, __aeabi_dmul, __aeabi_ddiv, __aeabi_drsub)
}

static unsigned long slow_chain(double seed, long n)
{
	CHAIN(__soft_dadd, __soft_dmul, __soft_ddiv, __soft_drsub)
}

/* Is a calculation under way? */
static int under_way(void)
{
	long r;

	asm volatile("mrc2 p4, #0, %0, c0, c0, #1" : "=r"(r));
	return r < 0;
}

static volatile unsigned long handled, halfway;
static volatile int wrong;

/* It calculates too, and lets others run, wherever it came */
static void calculate(int sig)
{
	static unsigned long want;
	unsigned long got;

	halfway += under_way();
	got = fast_chain(2.5, 5);

	if (!want)
		want = slow_chain(2.5, 5);
	if (got != want)
		wrong = 1;
	if (++handled % 4 == 0)
		yield();
	signal(sig, calculate);
}

/* GCC's sums are not always right: with one number 2^33 times the other, a difference can
   be one off in the last place. Those are left out, and some of them are in known[] */
static int gcc_wrong(double x, double y)
{
	number a, b;
	int d;

	a.d = x;
	b.d = y;
	d = (int)(a.w[1] >> 20 & 0x7FF) - (int)(b.w[1] >> 20 & 0x7FF);
	return d == 33 || d == -33;
}

static int known_sums(void)
{
	static const struct {
		number a, b, sum;
	} known[] = {
		{{.w = {0x00000000, 0xc3300000}}, {.w = {0x80f245c9, 0x412b3c6c}}, {.w = {0xffe4c393, 0xc32fffff}}},
		{{.w = {0x4b1e6e3f, 0xddec0750}}, {.w = {0x00000000, 0x5ff00000}}, {.w = {0xffe3f8b0, 0x5fefffff}}},
		{{.w = {0xa94f0f2e, 0x5df7841b}}, {.w = {0x00000001, 0xe0000000}}, {.w = {0xffe87be6, 0xdfffffff}}},
		{{.w = {0x00000002, 0x44c00000}}, {.w = {0x00180000, 0xc2bcee4e}}, {.w = {0xffe311b6, 0x44bfffff}}},
	};
	unsigned i;
	int ok = 1;

	for (i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
		ok &= same_number(__aeabi_dadd(known[i].a.d, known[i].b.d), known[i].sum.d);
		ok &= same_number(__aeabi_dsub(known[i].a.d, -known[i].b.d), known[i].sum.d);
		ok &= same_number(__aeabi_drsub(-known[i].b.d, known[i].a.d), known[i].sum.d);
	}
	return ok;
}

static void doubles(void)
{
	unsigned i, k, wrong_ones;
	double x, y;
	int pid[4], st, ok, left;

	for (k = 0; k < 5; k++) {
		for (x = 1, wrong_ones = 0, i = 0; i < 30000; i++) {
			y = some_number(x);
			if (k < 3 && gcc_wrong(x, y))
				;
			else if (!same_number(sums[k].fast(x, y), sums[k].slow(x, y)) && wrong_ones++ < 3)
				show_pair(sums[k].name, x, y);
			x = some_number(y);
		}
		result(sums[k].name, !wrong_ones);
	}
	result("sums that GCC has wrong", known_sums());
	for (k = 0; k < 5; k++) {
		for (x = 1, wrong_ones = 0, i = 0; i < 20000; i++) {
			y = some_number(x);
			if (tests[k].fast(x, y) != tests[k].slow(x, y) && wrong_ones++ < 3)
				show_pair(tests[k].name, x, y);
			x = some_number(y);
		}
		result(tests[k].name, !wrong_ones);
	}
	for (ok = 1, i = 0; i < 20000; i++) {
		k = next_random() >> (i & 31);
		if (i & 32)
			k = -k;
		ok &= same_number(__aeabi_i2d(k), __soft_i2d(k));
		ok &= same_number(__aeabi_ui2d(k), __soft_ui2d(k));
	}
	result("from whole numbers", ok);

	/* The timer and signals stop them in the middle of calculations */
	fflush(stdout);
	for (i = 0; i < 4; i++) {
		pid[i] = fork();
		if (pid[i] == 0) {
			unsigned long want = slow_chain(i + 1.1, 3000);

			signal(SIGCHLD, calculate);
			for (k = 0; k < 100 || (halfway < 2 && k < 3000); k++)
				if (fast_chain(i + 1.1, 3000) != want)
					wrong = 1;
			signal(SIGCHLD, SIG_IGN);
			if (under_way())
				wrong = 1;
			_exit(wrong ? 1 : halfway < 2 ? 2 : 0);
		}
	}
	for (ok = left = 1; left; ) {
		for (left = 0, i = 0; i < 4; i++)
			if (pid[i] > 0) {
				if (waitpid(pid[i], &st, WNOHANG) == pid[i]) {
					if (st) {
						sprintf(buf, "      program %u: status %04x\n", i, st);
						say(buf);
						ok = 0;
					}
					pid[i] = 0;
				} else {
					left = 1;
					kill(pid[i], SIGCHLD);
				}
			} else if (pid[i] < 0)
				ok = 0;
		/* Now and then they may also run for longer */
		if (next_random() >> 29)
			yield();
		else
			usleep(20000);
	}
	result("4 programs with signals", ok);
}
#endif

static const struct {
	const char *name;
	void (*run)(void);
} groups[] = {
	{"library", library},
	{"kernel", kernel},
#ifdef __ARM_ARCH_8M_MAIN__
	{"doubles", doubles},
#endif
	{"protect", protect},
	{"swap", swap},
	{"disk", disk},
	{"tmp", tmp},
	{"shell", run_shell},
	{"commands", run_commands},
	{"crash", crash},
	{"runaway", runaway},
	{NULL, NULL}
};

/* It has to be a real directory of ours, as it gets emptied */
static int own(const char *dir)
{
	struct stat st;

	if (mkdir(dir, 0700) == -1 && errno != EEXIST)
		return -1;
	if (lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
			chdir(dir))
		return -1;
	empty(".", 2);
	return 0;
}

static int prepare(void)
{
	int i;

	if (own(VAR_) || own(DIR_))
		return -1;
	for (i = 0; files[i][0]; i++)
		if (spew(files[i][0], files[i][1]))
			return -1;
	return spew("f3", files[1][1]);
}

static void usage(void)
{
	int i;

	fputs("usage: selftest [-v] [-n times] [group...]\ngroups:", stderr);
	for (i = 0; groups[i].name; i++)
		fprintf(stderr, " %s", groups[i].name);
	fputs("\n", stderr);
	exit(2);
}

int main(int argc, char *argv[])
{
	int i, g, c, pass, times = 1, total = 0, failed = 0;
	time_t t;
	char line[80];

	while ((c = getopt(argc, argv, "vn:")) != -1) {
		if (c == 'v')
			verbose = 1;
		else if (c == 'n' && atoi(optarg) > 0)
			times = atoi(optarg);
		else
			usage();
	}
	for (i = optind; i < argc; i++) {
		for (g = 0; groups[g].name && strcmp(groups[g].name, argv[i]); g++);
		if (!groups[g].name)
			usage();
	}
	umask(022);
	unlink(LOG);
	logf_ = fopen(LOG, "w");
	if (!logf_)
		perror(LOG);
	time(&t);
	say("selftest ");
	say(ctime(&t));
	for (pass = 1; pass <= times; pass++) {
		if (times > 1) {
			sprintf(line, "pass %d of %d\n", pass, times);
			say(line);
		}
		if (prepare()) {
			perror("selftest: " DIR_ " or " VAR_);
			return 2;
		}
		for (g = 0; groups[g].name; g++) {
			for (i = optind; i < argc && strcmp(groups[g].name, argv[i]); i++);
			if (optind < argc ? i == argc : groups[g].run == crash || groups[g].run == runaway)
				continue;
			good = bad = 0;
			seed = 1;
			groups[g].run();
			sprintf(line, "%s: %d ok, %d failed\n", groups[g].name, good, bad);
			say(line);
			total += good + bad;
			failed += bad;
			/* In case the next group stops everything */
			if (logf_)
				fflush(logf_);
			sync();
		}
	}
	empty(".", 2);
	chdir("/");
	rmdir(DIR_);
	rmdir(VAR_);
	if (failed)
		sprintf(line, "%d of %d FAILED, see " LOG "\n", failed, total);
	else
		sprintf(line, "all %d passed\n", total);
	say(line);
	if (logf_)
		fclose(logf_);
	return failed != 0;
}
