#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define STDIN_FILENO   0
#define STDOUT_FILENO  1
#define STDERR_FILENO  2

static void remove_suffix(char *name, char *suffix)
{
    char *np, *sp;

    np = name + strlen(name);
    sp = suffix + strlen(suffix);

    while (np > name && sp > suffix)
	if (*--np != *--sp)
	    return;

    if (np > name)
	*np = '\0';
}


char *basename(char *name)
{
    char *base;

    base = rindex(name, '/');
    return base && base[1] ? base + 1 : name;
}


void strip_trailing_slashes(char *path)
{
    int last;

    last = strlen(path) - 1;
    while (last > 0 && path[last] == '/')
	path[last--] = '\0';
}


int main(int argc, char *argv[])
{
    char *line;

    if (argc != 2 && argc != 3) {
	write(STDERR_FILENO, "usage: basename name [ending]\n", 30);
	return 1;
    } else {
	strip_trailing_slashes(argv[1]);
	line = basename(argv[1]);
	if (argc == 3)
	    remove_suffix(line, argv[2]);
	write(STDOUT_FILENO, line, strlen(line));
	write(STDOUT_FILENO, "\n", 1);
    }
    
    return 0;
}
