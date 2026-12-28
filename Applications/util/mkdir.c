#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

static mode_t newmode;

static void writes(const char *p)
{
    write(2, p, strlen(p));
}

/* With -p one that is there already is fine */
static int make_one(const char *name, int parent)
{
    struct stat st;

    if (mkdir(name, newmode) == 0)
	return 0;
    if (parent && errno == EEXIST && stat(name, &st) == 0) {
	if (S_ISDIR(st.st_mode))
	    return 0;
	errno = ENOTDIR;
    }
    return 1;
}

static int make_dir(char *name, int parent)
{
    char *p = name + strlen(name);
    int err;

    /* A / at the end does not count */
    while (p > name + 1 && p[-1] == '/')
	*--p = 0;
    if (parent) {
	/* First the ones on the way, from the top down */
	for (p = name; *p == '/'; p++);
	while ((p = strchr(p, '/')) != NULL) {
	    *p = 0;
	    err = make_one(name, 1);
	    *p = '/';
	    if (err)
		return 1;
	    while (*p == '/')
		p++;
	}
    }
    return make_one(name, parent);
}

int main(int argc, char *argv[])
{
    int i = 1, parent = 0, er = 0;

    if (argc > 1 && strcmp(argv[1], "-p") == 0) {
	parent = 1;
	i++;
    }
    if (i >= argc || argv[i][0] == '-') {
	writes("mkdir: usage: mkdir [-p] directory ...\n");
	return 1;
    }
    newmode = 0777 & ~umask(0);

    for (; i < argc; i++) {
	if (make_dir(argv[i], parent)) {
	    writes("mkdir: cannot create directory '");
	    writes(argv[i]);
	    perror("'");
	    er = 1;
	}
    }
    return er;
}
