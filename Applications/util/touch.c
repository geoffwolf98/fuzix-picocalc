/* touch: set the times of files, and make those that are not there */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <utime.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>

static void usage(void)
{
    fputs("usage: touch [-acm] [-t [[CC]YY]MMDDhhmm[.SS]] [-d date] [-r file] file ...\n", stderr);
    exit(1);
}

static void bad_time(const char *s)
{
    fprintf(stderr, "touch: not a time: '%s'\n", s);
    exit(1);
}

/* n digits. *p is NULL after a mistake */
static int digits(const char **p, int n)
{
    int v = 0;

    while (*p && n--) {
        if (**p < '0' || **p > '9') {
            *p = NULL;
            return 0;
        }
        v = v * 10 + *(*p)++ - '0';
    }
    return v;
}

/* mktime() makes the 2nd of March out of the 30th of February */
static time_t make_time(struct tm *tm, int utc, const char *s)
{
    struct tm was = *tm;
    time_t t;

    if (tm->tm_mon < 0 || tm->tm_mon > 11 || tm->tm_mday < 1 || tm->tm_mday > 31 ||
        tm->tm_hour > 23 || tm->tm_min > 59 || tm->tm_sec > 59)
        bad_time(s);
    tm->tm_isdst = -1;
    t = utc ? timegm(tm) : mktime(tm);
    if (tm->tm_mday != was.tm_mday || tm->tm_mon != was.tm_mon)
        bad_time(s);
    return t;
}

/* -t [[CC]YY]MMDDhhmm[.SS] */
static time_t from_digits(const char *s)
{
    const char *p = s;
    size_t n = strcspn(s, ".");
    time_t t = time(NULL);
    struct tm tm = *localtime(&t);
    int c;

    if (n == 12) {
        c = digits(&p, 2);
        tm.tm_year = c * 100 + digits(&p, 2) - 1900;
    } else if (n == 10) {
        c = digits(&p, 2);
        tm.tm_year = c < 69 ? c + 100 : c;
    } else if (n != 8)
        bad_time(s);
    tm.tm_mon = digits(&p, 2) - 1;
    tm.tm_mday = digits(&p, 2);
    tm.tm_hour = digits(&p, 2);
    tm.tm_min = digits(&p, 2);
    tm.tm_sec = 0;
    if (p && *p == '.') {
        p++;
        tm.tm_sec = digits(&p, 2);
    }
    if (p == NULL || *p)
        bad_time(s);
    return make_time(&tm, 0, s);
}

/* -d 2026-12-29, with 18:57 or 18:57:30 after a space or T, and Z for UTC.
   Or @ and seconds since 1970 */
static time_t from_text(const char *s)
{
    const char *p = s;
    struct tm tm;
    char *end;
    time_t t;
    int utc = 0;

    if (*s == '@') {
        t = strtol(s + 1, &end, 10);
        if (end == s + 1 || *end)
            bad_time(s);
        return t;
    }
    memset(&tm, 0, sizeof(tm));
    tm.tm_year = digits(&p, 4) - 1900;
    if (p && *p++ != '-')
        p = NULL;
    tm.tm_mon = digits(&p, 2) - 1;
    if (p && *p++ != '-')
        p = NULL;
    tm.tm_mday = digits(&p, 2);
    if (p && (*p == ' ' || *p == 'T')) {
        p++;
        tm.tm_hour = digits(&p, 2);
        if (p && *p++ != ':')
            p = NULL;
        tm.tm_min = digits(&p, 2);
        if (p && *p == ':') {
            p++;
            tm.tm_sec = digits(&p, 2);
        }
    }
    if (p && *p == 'Z') {
        p++;
        utc = 1;
    }
    if (p == NULL || *p)
        bad_time(s);
    return make_time(&tm, utc, s);
}

int main(int argc, char *argv[])
{
    int i, fd, res, er = 0, ncreate = 0, only_a = 0, only_m = 0;
    struct utimbuf set, t;
    struct stat s;

    set.actime = set.modtime = time(NULL);
    while ((i = getopt(argc, argv, "acmt:d:r:")) != EOF) {
        switch (i) {
        case 'a':
            only_a = 1;
            break;
        case 'c':
            ncreate = 1;
            break;
        case 'm':
            only_m = 1;
            break;
        case 't':
            set.actime = set.modtime = from_digits(optarg);
            break;
        case 'd':
            set.actime = set.modtime = from_text(optarg);
            break;
        case 'r':
            if (stat(optarg, &s) < 0) {
                fprintf(stderr, "touch: %s: %s\n", optarg, strerror(errno));
                return 1;
            }
            set.actime = s.st_atime;
            set.modtime = s.st_mtime;
            break;
        default:
            usage();
        }
    }
    if (optind == argc)
        usage();
    for (i = optind; i < argc; i++) {
        res = stat(argv[i], &s);
        if (res < 0 && errno == ENOENT) {
            /* -c: say nothing about files that are not there */
            if (ncreate)
                continue;
            fd = open(argv[i], O_WRONLY | O_CREAT, 0666);
            if (fd >= 0) {
                close(fd);
                res = stat(argv[i], &s);
            }
        }
        if (res == 0) {
            t = set;
            if (only_a && !only_m)
                t.modtime = s.st_mtime;
            if (only_m && !only_a)
                t.actime = s.st_atime;
            res = utime(argv[i], &t);
        }
        if (res) {
            fprintf(stderr, "touch: cannot touch '%s': %s\n", argv[i], strerror(errno));
            er = 1;
        }
    }
    return er;
}
