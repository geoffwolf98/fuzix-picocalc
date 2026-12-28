/* The parts of BusyBox that adduser, addgroup and deluser use, on top of the FUZIX library */
#ifndef LIBBB_H
#define LIBBB_H
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <sys/types.h>
#include <sys/stat.h>

#define ENABLE_ADDUSER 1
#define ENABLE_ADDGROUP 1
#define ENABLE_DELUSER 1
#define ENABLE_DELGROUP 1
#define ENABLE_PASSWD 0
#define ENABLE_CHPASSWD 0
#define ENABLE_SELINUX 0
#define ENABLE_LONG_OPTS 1
#define ENABLE_FEATURE_SHADOWPASSWDS 0
#define ENABLE_FEATURE_ADDUSER_TO_GROUP 1
#define ENABLE_FEATURE_DEL_USER_FROM_GROUP 1
#define ENABLE_FEATURE_CLEAN_UP 0
#define CONFIG_FIRST_SYSTEM_ID 101
#define CONFIG_LAST_SYSTEM_ID 999
#define CONFIG_LAST_ID 30000
#define LOGIN_NAME_MAX 33

#define FAST_FUNC
#define ALIGN1
#define UNUSED_PARAM __attribute__((unused))
#define NORETURN __attribute__((noreturn))
#define MAIN_EXTERNALLY_VISIBLE
#define No_argument "\0"
#define Required_argument "\1"

#ifndef ETC
#define ETC "/etc/"
#define HOME "/home/"
#endif
#define bb_path_passwd_file ETC "passwd"
#define bb_path_group_file ETC "group"
#define bb_path_shadow_file NULL
#define bb_path_gshadow_file NULL
#define bb_msg_perm_denied_are_you_root "only root can do this"

extern const char *applet_name;
extern unsigned option_mask32;

#define bb_simple_error_msg_and_die(s) bb_error_msg_and_die("%s", s)
#define bb_simple_perror_msg(s) bb_perror_msg("%s", s)
#define bb_perror_nomsg() bb_perror_msg("can't write")
void bb_error_msg(const char *f, ...);
void bb_perror_msg(const char *f, ...);
void bb_error_msg_and_die(const char *f, ...) NORETURN;
void bb_show_usage(void) NORETURN;

unsigned getopt32long(char **argv, const char *opts, const char *longopts, ...);
#define xasprintf bb_xasprintf
#define xstrdup bb_xstrdup
char *xasprintf(const char *f, ...);
char *xstrdup(const char *s);
char *xmalloc_fgetline(FILE *f);
unsigned xatou_range(const char *s, unsigned low, unsigned high);
#define itoa(n) xasprintf("%u", (unsigned)(n))
#define utoa(n) xasprintf("%u", (unsigned)(n))
#define strchrnul bb_strchrnul
char *strchrnul(const char *s, int c);
#define strsep bb_strsep
char *strsep(char **s, const char *delim);
char *is_prefixed_with(const char *s, const char *key);
#define last_char_is(s, c) (*(s) && (s)[strlen(s) - 1] == (c))
#define overlapping_strcpy(d, s) memmove(d, s, strlen(s) + 1)
#define xmalloc_follow_symlinks xstrdup
FILE *fopen_or_warn(const char *name, const char *mode);
#define xfdopen_for_write(fd) fdopen(fd, "w")
#define selinux_preserve_fcontext(fd) ((void)0)

/* No locks on files here: only one can make passwd+, and that is the lock */
#define flock bb_flock
struct flock { int l_type, l_whence; long l_start, l_len; };
#undef F_WRLCK
#undef F_UNLCK
#undef F_SETLK
#define F_WRLCK 1
#define F_UNLCK 2
#define F_SETLK 0
#define fcntl(fd, what, lock) ((void)(lock), 0)

struct passwd *xgetpwnam(const char *name);
struct group *xgetgrnam(const char *name);
#define xuname2uid(name) (xgetpwnam(name)->pw_uid)
#define xgroup2gid(name) (xgetgrnam(name)->gr_gid)
const char *get_shell_name(void);
void die_if_bad_username(const char *name);
int update_passwd(const char *filename, const char *name, const char *data, const char *member);
int remove_home(const char *dir);

int adduser_main(int argc, char **argv);
int addgroup_main(int argc, char **argv);
int deluser_main(int argc, char **argv);
#endif
