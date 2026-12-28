/* Prints what the library makes of dates, random numbers, tables and trees. run.sh compares
   it with what the library of this computer makes of the same */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <search.h>

static int cmp(const void *a, const void *b) { return strcmp(a, b); }
static void walk(const void *n, VISIT v, int level) { if (v == postorder || v == leaf) printf("%s ", *(char **)n); }

int main(int argc, char *argv[])
{
	static const char *f[] = { "%a %A %b %B %h", "%c", "%C %d %D %e %F", "%g %G %V", "%H %I %j %m %M %p", "%r|%R|%T|%x|%X", "%u %U %w %W %y %Y", "%s %z %Z%%%n%t", "%Ey %Od" };
	static char key[40][8];
	unsigned short x[3] = { 1, 2, 3 }, p[7] = { 9, 8, 7, 0x1235, 0x5678, 0x9a, 13 }, *o;
	char b[200];
	struct tm t, u;
	time_t v;
	void *root = NULL, *r;
	ENTRY e, *q;
	long i;
	int j;

	putenv("TZ=GMT0");
	tzset();
	for (i = 0; i < 700; i++) {
		v = (time_t)i * 3000017 + i % 7 * 86399 - (i % 3 ? 0 : 400000000);
		gmtime_r(&v, &t);
		printf("%ld:", (long)v);
		j = i % 9;
		printf(" %d %s\n", (int)strftime(b, sizeof(b), f[j], &t), b);
		u = t;
		printf("%ld", (long)mktime(&u));
		/* Out of their range */
		memset(&u, 0, sizeof(u));
		u.tm_year = 72 + i % 60; u.tm_mon = i * 7 % 61 - 30; u.tm_mday = i * 13 % 900 - 400;
		u.tm_hour = i * 5 % 100 - 50; u.tm_min = i * 11 % 500 - 250; u.tm_sec = i * 17 % 9000 - 4500;
		printf(" %ld", (long)mktime(&u));
		printf(" %d-%d-%d %d:%d:%d %d %d\n", u.tm_year, u.tm_mon, u.tm_mday, u.tm_hour, u.tm_min, u.tm_sec, u.tm_wday, u.tm_yday);
	}
	v = 1e9; gmtime_r(&v, &t);
	for (i = 0; i < 12; i++) { j = strftime(b, i, "%Y-%m-%d", &t); printf("%d %s;", j, j ? b : ""); }
	puts(ctime_r(&v, b));

	srand48(-12345);
	for (i = 0; i < 40; i++) {
		printf("%.17g ", drand48()); printf("%ld ", lrand48()); printf("%ld ", mrand48());
		printf("%.17g ", erand48(x)); printf("%ld ", nrand48(x)); printf("%ld\n", jrand48(x));
	}
	o = seed48(x); printf("%x %x %x %ld\n", o[0], o[1], o[2], lrand48());
	lcong48(p); for (i = 0; i < 9; i++) printf("%ld ", mrand48());
	srand48(7); printf("%ld\n", mrand48());

	for (i = 1; i && i < 0x40000000; i = i * 3 + 1) printf("%s %ld ", l64a(i), a64l(l64a(i)));
	printf("%s. %ld %ld\n", l64a(0), a64l("zz1"), a64l("./0"));
	for (i = 0; i < 6; i++) { char *s = strndup("abcd", i); printf("%s %d,", s, (int)strlen(s)); free(s); }
	puts("");

	hcreate(30);
	for (i = 0; i < 40; i++) sprintf(key[i], "k%ld", i * 37 % 40);
	for (i = 0; i < 30; i++) { e.key = key[i]; e.data = (char *)key[39 - i]; q = hsearch(e, ENTER); if (!q) puts("full"); }
	for (i = 0; i < 40; i++) { e.key = key[i]; q = hsearch(e, FIND); printf("%s=%s ", key[i], q ? (char *)q->data : "-"); }
	hdestroy(); puts("");
	for (i = 0; i < 40; i++) if (!tsearch(key[i], &root, (void *)cmp)) puts("no memory");
	twalk(root, (void *)walk); puts("");
	for (i = 0; i < 40; i += 3) if (!tdelete(key[i], &root, (void *)cmp)) puts("not there");
	for (i = 0; i < 40; i++) { r = tfind(key[i], &root, (void *)cmp); printf("%s ", r ? *(char **)r : "-"); }
	puts(""); twalk(root, (void *)walk); puts("");
	return 0;
}
