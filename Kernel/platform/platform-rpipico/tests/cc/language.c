#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <setjmp.h>
#include <stdarg.h>
#include <math.h>
#include <ctype.h>
#include <errno.h>
static int cmp();
int add(a, b, c, d) int a; char *b; char c; float d;
{ return a + strlen(b) + c + d; }
static int cmp(a, b) const void *a, *b; { return *(int *)a - *(int *)b; }
struct tree { struct tree *l, *r; int v; char name[7]; } *root;
union u { int i; char c[8]; double d; };
enum col { RED, GREEN = 5, BLUE };
typedef struct { char tag; union u val; } item;
typedef int (*op)(int, int);
int plus(int a, int b) { return a + b; } int minus(int a, int b) { return a - b; }
op ops[] = { plus, minus, 0 };
struct { char *n; int v[3]; } tab[] = { {"one", {1, 2, 3}}, {"two", {4}}, };
int m[][3] = { {1,2,3}, {4,5}, {7}, };
void ins(struct tree **t, int v) { if (!*t) { *t = calloc(1, sizeof **t); (*t)->v = v; sprintf((*t)->name, "n%d", v); } else ins(v < (*t)->v ? &(*t)->l : &(*t)->r, v); }
void walk(struct tree *t) { if (t) { walk(t->l); printf("%d:%s ", t->v, t->name); walk(t->r); } }
double avg(int n, ...) { va_list ap; double s = 0; int i; va_start(ap, n); for (i = 0; i < n; i++) s += i & 1 ? va_arg(ap, double) : va_arg(ap, int); va_end(ap); return s / n; }
void say(char *f, ...) { va_list ap; va_start(ap, f); vprintf(f, ap); va_end(ap); }
jmp_buf jb; void deep(int n) { if (n) deep(n - 1); else longjmp(jb, 42); }
char *names[3] = { "x", "yy" }; static int counter(void) { static int n = 10; return n++; }
int main(int argc, char *argv[])
{
	int a[10], i, *p; item it[3]; time_t t = 1000000000; struct tm *tm; char b[80]; enum col c = BLUE; long long big = 1;
	printf("%d\n", add(1, "abc", 'a', 2.5));
	for (i = 0; i < 10; i++) a[i] = i * 7919 % 101;
	qsort(a, 10, sizeof(int), cmp); for (p = a; p < a + 10; p++) printf("%d ", *p); printf("%d\n", (int)(p - a));
	for (i = 0; i < 8; i++) ins(&root, i * 5 % 8); walk(root); puts("");
	printf("%d %d %d %d\n", (int)sizeof(item), (int)sizeof(struct tree), (int)sizeof tab, c);
	it[1].val.d = 2.5; it[1].tag = 'q'; it[2] = it[1]; printf("%g %c %d\n", it[2].val.d, it[2].tag, it[2].val.c[7]);
	for (i = 0; ops[i]; i++) printf("%d ", ops[i](9, 4)); printf("%d %s %d %d\n", (*ops[0])(1, 2), tab[1].n, tab[0].v[2], tab[1].v[1]);
	for (i = 0; i < sizeof m / sizeof m[0]; i++) for (int j = 0; j < 3; j++) printf("%d,", m[i][j]); puts("");
	printf("%g\n", avg(5, 1, 2.5, 3, 4.5, 5)); say("%s %d %.3f %d\n", "va", 5, 3.14159, (int)((1LL << 40) / 1000000007));
	tm = gmtime(&t); printf("%d-%d-%d %s", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, asctime(tm));
	if ((i = setjmp(jb)) == 0) deep(5); printf("jump %d\n", i);
	printf("%.6f %.6f %.6f %g\n", sin(1.0), sqrt(2), pow(2, 0.5), atof("1e-3")); for (i = 0; i < 25; i++) big *= 3; printf("%d %d\n", (int)(big / 1000000), (int)(big % 1000000));
	counter(); counter(); printf("%d %s %d\n", counter(), names[1], names[2] == NULL);
	strcpy(b, "Hello"); for (i = 0; b[i]; i++) if (isupper(b[i])) b[i] = tolower(b[i]); else b[i] ^= 32; puts(b);
	i = 3; do { if (i == 2) continue; printf("%d", i); } while (i--); again: if (++i < 3) goto again; printf(" %d\n", i);
	{ char q[] = "a\tb\x41\101\"", *s = "one" " two"; printf("%d %s %s\n", (int)sizeof q, q, s); }
	printf("%d %d %d\n", 'a', '\n', '\''); (void)argc; return argc > 5 ? 1 : 0;
}
