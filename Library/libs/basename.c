#include <libgen.h>
#include <string.h>

/* A / at the end does not count, and is taken away */
char *basename(char *p)
{
    char *e;

    if (p == NULL || *p == 0)
        return ".";
    for (e = p + strlen(p); e > p + 1 && e[-1] == '/'; )
        *--e = 0;
    e = strrchr(p, '/');
    return e == NULL || e[1] == 0 ? p : e + 1;
}
