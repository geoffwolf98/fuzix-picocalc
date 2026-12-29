#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

static mode_t newmode;
static int verbose;

static void writes(const char *p)
{
    write(2, p, strlen(p));
}

/* With -p one that is there already is fine */
static int make_one(const char *name, int parent, mode_t mode)
{
    struct stat st;

    if (mkdir(name, mode) == 0) {
	if (verbose) {
	    /* No printf: this is linked without the end of stdio */
	    write(1, "mkdir: created directory '", 26);
	    write(1, name, strlen(name));
	    write(1, "'\n", 2);
	}
	return 0;
    }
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
	    /* We have to get into these ourselves, whatever umask says */
	    err = make_one(name, 1, newmode | 0300);
	    *p = '/';
	    if (err)
		return 1;
	    while (*p == '/')
		p++;
	}
    }
    return make_one(name, parent, newmode);
}

int main(int argc, char *argv[])
{
    int c, i, parent = 0, er = 0;
    long mode = -1;
    char *end;

    while ((c = getopt(argc, argv, "m:pv")) != -1) {
	if (c == 'p')
	    parent = 1;
	else if (c == 'v')
	    verbose = 1;
	else if (c == 'm') {
	    mode = strtol(optarg, &end, 8);
	    if (*end || end == optarg || mode < 0 || mode > 07777) {
		writes("mkdir: -m wants a number such as 755\n");
		return 1;
	    }
	} else
	    optind = argc;
    }
    i = optind;
    if (i >= argc) {
	writes("mkdir: usage: mkdir [-pv] [-m mode] directory ...\n");
	return 1;
    }
    newmode = 0777 & ~umask(0);

    for (; i < argc; i++) {
	if (make_dir(argv[i], parent)) {
	    writes("mkdir: cannot create directory '");
	    writes(argv[i]);
	    perror("'");
	    er = 1;
	} else if (mode != -1 && chmod(argv[i], mode)) {
	    /* Only the last one gets the mode, the ones on the way do not */
	    perror(argv[i]);
	    er = 1;
	}
    }
    return er;
}
