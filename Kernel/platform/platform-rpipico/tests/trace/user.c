/* What the programs ask of the system. See run.sh */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <dirent.h>
#include <sys/stat.h>

extern int kernel_ioctl(int, void *), tool(int, char **);
extern void setup(void);
struct one { char b[52]; };
extern void show(void *) __attribute__((weak));

int t_open(const char *n, int how, ...) { return 9; }
int t_fcntl(int fd, int c, ...) { return 0; }
int t_getpid(void) { return 10; }
int t_kill(int p, int s) { printf("kill %d %d\n", p, s); return 0; }
int t_ioctl(int fd, int request, void *data)
{
	int r = kernel_ioctl(request, data);
	if (r < 0) { errno = -r; return -1; }
	return r;
}
void show_these(void *r, int n) { int i; for (i = 0; i < n; i++) if (show) show((struct one *)r + i); }

/* A small disk */
static const struct { const char *name; int ino, mode, links; } disk[] = {
	{ "/", 1, S_IFDIR, 4 }, { "/dev", 29, S_IFDIR, 2 }, { "/etc", 40, S_IFDIR, 2 }, { "/note", 41, S_IFREG, 1 },
	{ "/dev/tty1", 30, S_IFCHR, 1 }, { "/etc/passwd", 31, S_IFREG, 1 } };
#define N 6
int t_stat(const char *n, struct stat *s)
{
	int i;
	for (i = 0; i < N; i++)
		if (!strcmp(disk[i].name, n)) {
			memset(s, 0, sizeof(*s)); s->st_ino = disk[i].ino; s->st_mode = disk[i].mode; s->st_nlink = disk[i].links;
			return 0;
		}
	errno = ENOENT; return -1;
}
static char where[40]; static int at;
DIR *t_opendir(const char *n) { strcpy(where, n); at = 0; return (DIR *)where; }
int t_closedir(DIR *d) { return 0; }
struct dirent *t_readdir(DIR *d)
{
	static struct dirent e;
	int l = where[1] ? strlen(where) : 0;
	while (at < N) {
		const char *n = disk[at++].name;
		if (strncmp(n, where, l) == 0 && n[l] == '/' && n[l + 1] && !strchr(n + l + 1, '/')) {
			strcpy(e.d_name, n + l + 1); e.d_ino = disk[at - 1].ino; return &e;
		}
	}
	return NULL;
}
#undef main
int main(int c, char **v) { setvbuf(stdout, NULL, _IONBF, 0); setup(); return tool(c, v); }
