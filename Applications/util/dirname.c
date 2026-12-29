#include <string.h>
#include <unistd.h>
#define STDIN_FILENO   0
#define STDOUT_FILENO  1
#define STDERR_FILENO  2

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

    if (argc < 2) {
	write(STDERR_FILENO, "usage: dirname name ...\n", 24);
	return 1;
    }
    while (*++argv) {
	strip_trailing_slashes(*argv);
	line = rindex(*argv, '/');
	if (line == NULL) {
	    line = ".";
	} else {
	    while (line > *argv && *line == '/')
		--line;
	    line[1] = 0;
	    line = *argv;
	}

	write(STDOUT_FILENO, line, strlen(line));
	write(STDOUT_FILENO, "\n", 1);
    }
    return 0;
}
