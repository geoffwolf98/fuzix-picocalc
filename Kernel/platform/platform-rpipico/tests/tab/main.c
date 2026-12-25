/* The line editor and Tab key of fsh, without the shell */
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <stdlib.h>
#include "syscalls.h"
#include <readline/readline.h>

int complete(const char *, size_t, int, char *, size_t);
const char *complete_path(void) { return getenv("TESTPATH"); }
static const char *builtin[] = {"cd", "read", "exit", "export", "exec", 0};
const char *complete_builtin(int n) { return builtin[n]; }

static DIR *dir;
static int dirfd_;
int _getdirent(int fd, void *b, int len)
{
	struct dirent *d;
	struct __dirent *k = b;
	if (!dir) { dir = fdopendir(dup(fd)); rewinddir(dir); }
	d = readdir(dir);
	if (!d) { closedir(dir); dir = 0; return 0; }
	memset(b, 0, 32);
	k->d_ino = 1;
	memcpy(k->d_name, d->d_name, strlen(d->d_name) > 30 ? 30 : strlen(d->d_name));
	return 32;
}

static char history[2048];
int main(void)
{
	char *buf = malloc(200);
	int n;
	rl_hinit(history, sizeof(history));
	rl_tab = complete;
	while ((n = rl_edit(0, 1, "# ", buf, 200)) != -1)
		if (n >= 0)
			printf("[%.*s]\n", n, buf), fflush(stdout);
	return 0;
}
