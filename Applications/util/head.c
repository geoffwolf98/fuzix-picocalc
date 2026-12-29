/*
 *	Head-light: A stdio free implementation of the head command for Fuzix
 *	Alan Cox (c) 2015. GPLv2
 *
 *	head [-qv] [-n lines] [-c bytes] [-lines] [file ...]
 */

#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

static char buffer[512];
static long count = 10;		/* Default */
static int bytes;		/* count is of bytes, not of lines */
static int status;

static void err(const char *p)
{
  write(2, p, strlen(p));
}

static void fail(const char *what, const char *name)
{
  const char *e = strerror(errno);

  err("head: ");
  err(what);
  err(name);
  err(": ");
  err(e);
  err("\n");
  status = 1;
}

static void put(const char *p, int l)
{
  if (write(1, p, l) != l) {
    fail("write", "");
    exit(1);
  }
}

static void head(int fd, const char *name)
{
  struct stat st;
  int copy = sizeof(buffer);
  long left = count;
  int l = 0, n;

  /* Others may want to read on after us: from a file we can go back, from
     anything else we may not take too much */
  if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode))
    copy = 1;
  while (left > 0) {
    if (bytes)
      copy = left < (long)sizeof(buffer) ? (int)left : (int)sizeof(buffer);
    l = read(fd, buffer, copy);
    if (l <= 0)
      break;
    if (bytes) {
      n = l;
      left -= l;
    } else
      for (n = 0; n < l && left > 0; n++)
        if (buffer[n] == '\n')
          left--;
    put(buffer, n);
    if (n < l)
      lseek(fd, (off_t)n - l, SEEK_CUR);
  }
  if (l < 0)
    fail("", name);
}

static void usage(void)
{
  err("usage: head [-qv] [-n lines] [-c bytes] [file ...]\n");
  exit(1);
}

static void number(const char *p)
{
  char *end;

  count = strtol(p, &end, 10);
  if (end == p || *end || count < 0)
    usage();
}

int main(int argc, char *argv[])
{
  int c, fd, first = 1, names = 0;

  /* The old way: head -5 */
  if (argc > 1 && argv[1][0] == '-' && argv[1][1] >= '0' && argv[1][1] <= '9') {
    number(argv[1] + 1);
    optind = 2;
  }
  while ((c = getopt(argc, argv, "c:n:qv")) != -1)
    switch (c) {
    case 'c':
    case 'n':
      bytes = c == 'c';
      number(optarg);
      break;
    case 'q':
      names = -1;
      break;
    case 'v':
      names = 1;
      break;
    default:
      usage();
    }
  argv += optind;
  if (!*argv)
    *--argv = "-";
  if (names == 0 && argv[1])
    names = 1;
  for (; *argv; argv++) {
    const char *name = *argv;

    fd = 0;
    if (strcmp(name, "-") == 0)
      name = "standard input";
    else if ((fd = open(name, O_RDONLY)) == -1) {
      fail("cannot open ", name);
      continue;
    }
    if (names > 0) {
      put("\n==> " + first, 5 - first);
      put(name, strlen(name));
      put(" <==\n", 5);
      first = 0;
    }
    head(fd, name);
    if (fd)
      close(fd);
  }
  return status;
}
