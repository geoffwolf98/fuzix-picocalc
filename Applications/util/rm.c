/* rm: remove files, and with -r directories and all that is in them */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>

#define KEEP 4			/* directories held open: 16 files at most */
#define DEEPEST 50	/* levels, for the stack: see Makefile.armm0 */

static char path[512];		/* where we are now */
static int depth;
static char recurse, force, ask, verbose;
static int bad;

static void writes(const char *p)
{
    write(2, p, strlen(p));
}

static void wrong(void)
{
    const char *why = strerror(errno);

    writes("rm: cannot remove '");
    writes(path);
    writes("': ");
    writes(why);
    writes("\n");
    bad = 1;
}

static void removed(const char *what)
{
    static char line[sizeof(path) + 24];

    if (!verbose)
        return;
    strcpy(line, what);
    strcat(line, path);
    strcat(line, "'\n");
    write(1, line, strlen(line));
}

static int yes(const char *what)
{
    char c, first = 0;

    if (!ask)
        return 1;
    writes(what);
    writes(path);
    writes("'? ");
    while (read(0, &c, 1) == 1 && c != '\n')
        if (!first)
            first = c;
    return first == 'y' || first == 'Y';
}

static void rm(void)
{
    struct stat s;
    struct dirent *e;
    DIR *d;
    unsigned len = strlen(path);
    int before = bad;
    off_t at;

    if (lstat(path, &s) == -1) {
        if (!force || errno != ENOENT)
            wrong();
        return;
    }
    if (!S_ISDIR(s.st_mode)) {
        if (yes("remove '")) {
            if (unlink(path))
                wrong();
            else
                removed("removed '");
        }
        return;
    }
    if (!recurse) {
        errno = EISDIR;
        wrong();
        return;
    }
    if (!yes("remove all in '"))
        return;
    if (depth >= DEEPEST) {
        writes("rm: '");
        writes(path);
        writes("' is too deep\n");
        bad = 1;
        return;
    }
    d = opendir(path);
    if (d == NULL) {
        wrong();
        return;
    }
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        if (len + strlen(e->d_name) + 2 > sizeof(path)) {
            errno = ENAMETOOLONG;
            wrong();
            continue;
        }
        path[len] = '/';
        strcpy(path + len + 1, e->d_name);
        at = depth < KEEP ? -1 : telldir(d);
        if (at != -1)
            closedir(d);
        depth++;
        rm();
        depth--;
        path[len] = 0;
        if (at != -1) {
            d = opendir(path);
            if (d == NULL) {
                wrong();
                return;
            }
            seekdir(d, at);
        }
    }
    closedir(d);
    /* What is still in it has been said */
    if (bad == before && yes("remove '")) {
        if (rmdir(path))
            wrong();
        else
            removed("removed directory '");
    }
}

int main(int argc, char *argv[])
{
    const char *p;
    int i;

    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "--") == 0) {
            i++;
            break;
        }
        for (p = argv[i] + 1; *p; p++)
            switch (*p) {
            case 'r':
            case 'R':
                recurse = 1;
                break;
            case 'f':
                force = 1;
                ask = 0;
                break;
            case 'i':
                ask = 1;
                break;
            case 'v':
                verbose = 1;
                break;
            default:
                i = argc + 1;
                p = "x";
            }
    }
    if (i > argc || (i == argc && !force)) {
        writes("usage: rm [-firv] file ...\n");
        return 1;
    }
    for (; i < argc; i++) {
        unsigned n = strlen(argv[i]);

        if (n >= sizeof(path)) {
            writes("rm: name too long\n");
            bad = 1;
            continue;
        }
        strcpy(path, argv[i]);
        while (n > 1 && path[n - 1] == '/')
            path[--n] = 0;
        p = strrchr(path, '/');
        p = p ? p + 1 : path;
        /* The top, and what we are in, are never meant */
        if (recurse && (*p == 0 || strcmp(p, ".") == 0 || strcmp(p, "..") == 0)) {
            writes("rm: not '");
            writes(path);
            writes("'\n");
            bad = 1;
            continue;
        }
        rm();
    }
    return bad;
}
