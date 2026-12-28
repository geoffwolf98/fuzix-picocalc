/* The accounts of the folder the test runs in, and nobody is asked to be root */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <fcntl.h>
#include <sys/stat.h>
#define ETC "etc/"
#define HOME "home/"
static FILE *pwf, *grf;
static struct passwd *t_getpwent(void) { if (!pwf) pwf = fopen(ETC "passwd", "r"); return fgetpwent(pwf); }
static struct group *t_getgrent(void) { return fgetgrent(grf); }
static struct passwd *t_getpwnam(const char *n) { struct passwd *p; if (pwf) fclose(pwf); pwf = NULL; while ((p = t_getpwent()) && strcmp(p->pw_name, n)); return p; }
static struct passwd *t_getpwuid(uid_t n) { struct passwd *p; if (pwf) fclose(pwf); pwf = NULL; while ((p = t_getpwent()) && p->pw_uid != n); return p; }
static struct group *t_getgrnam(const char *n) { struct group *p; if (grf) fclose(grf); grf = fopen(ETC "group", "r"); while ((p = t_getgrent()) && strcmp(p->gr_name, n)); return p; }
static struct group *t_getgrgid(gid_t n) { struct group *p; if (grf) fclose(grf); grf = fopen(ETC "group", "r"); while ((p = t_getgrent()) && p->gr_gid != n); return p; }
static int t_chown(const char *f, int u, int g) { printf("chown %s %d:%d\n", f, u, g); fflush(stdout); return 0; }
#define getpwent t_getpwent
#define getpwnam t_getpwnam
#define getpwuid t_getpwuid
#define getgrnam t_getgrnam
#define getgrgid t_getgrgid
#define chown t_chown
#define fchown(f, u, g) 0
#define geteuid() (getenv("NOTROOT") ? 5 : 0)
