/* date: show the date and time, as they are or with +format */
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void usage(void)
{
    write(2, "usage: date [-u] [+format]\n", 27);
    exit(EXIT_FAILURE);
}

int main(int argc, char *argv[])
{
    static char out[1024];
    const char *format = "+%a %b %e %H:%M:%S %Z %Y";
    struct tm *tm;
    time_t t;
    int utc = 0;
    size_t n;

    if (argc > 1 && strcmp(argv[1], "-u") == 0) {
        utc = 1;
        argc--;
        argv++;
    }
    if (argc == 2 && *argv[1] == '+')
        format = argv[1];
    else if (argc != 1)
        usage();

    time(&t);
    if (utc) {
        /* For %Z, %z and %s too */
        setenv("TZ", "UTC0", 1);
        tzset();
    }
    tm = localtime(&t);
    n = strftime(out, sizeof(out) - 1, format + 1, tm);
    if (n == 0 && format[1]) {
        write(2, "date: format too long\n", 22);
        return 1;
    }
    out[n++] = '\n';
    return write(1, out, n) != n;
}
