/* The parts of BusyBox that these commands use, on top of the FUZIX library */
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
#include <stdarg.h>
#include <stddef.h>
#include <ctype.h>
#include <limits.h>
#include <signal.h>
#include <sys/wait.h>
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
#define Optional_argument "\2"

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

extern int logmode;	/* LOGMODE_NONE: say nothing */
#define LOGMODE_NONE 0
#define LOGMODE_STDIO 1
extern int xfunc_error_retval;	/* what a command ends with after an error */
extern int only_names;	/* the values of options may not have a : in them */

/* Everything here is char for char: no Unicode, no large files */
#define ENABLE_EXPAND 1
#define ENABLE_UNEXPAND 1
#define IF_EXPAND(...) __VA_ARGS__
#define IF_UNEXPAND(...) __VA_ARGS__
#define ENABLE_UNICODE_SUPPORT 0
#define ENABLE_INCLUDE_SUSv2 1
#define ENABLE_DESKTOP 1
#define ENABLE_LFS 0
#define ENABLE_ASH_PRINTF 0
#define ENABLE_HUSH_PRINTF 0
#define IF_FEATURE_READLINK_FOLLOW(...) __VA_ARGS__
#define IF_NOT_FEATURE_READLINK_FOLLOW(...)
#define USE_FOR_NOMMU(...)
#define BB_MMU 1
#define NOINLINE __attribute__((noinline))
#define init_unicode() ((void)0)
#define unicode_status 0
#define UNICODE_ON 1
#define OFF_FMT "l"
typedef signed char smallint;
#define STDOUT_FILENO 1
#ifndef O_NONBLOCK
#define O_NONBLOCK O_NDELAY
#endif

unsigned getopt32(char **argv, const char *opts, ...);
extern const char bb_msg_standard_input[];
FILE *fopen_or_warn_stdin(const char *name);
int fclose_if_not_stdin(FILE *f);
char *xmalloc_fgets(FILE *f);
#define fputs_stdout(s) fputs(s, stdout)
#define bb_putchar putchar
void fflush_stdout_and_exit(int code) NORETURN;
#define fflush_stdout_and_exit_SUCCESS() fflush_stdout_and_exit(0)
#define xfunc_die() exit(1)
void *xmalloc(size_t n);
void *xzalloc(size_t n);
void *xrealloc(void *p, size_t n);
void xwrite(int fd, const void *p, size_t n);
#define xclose(fd) do { if (close(fd)) bb_perror_msg_and_die("close"); } while (0)
void bb_perror_msg_and_die(const char *f, ...) NORETURN;
#define bb_simple_perror_msg_and_die(s) bb_perror_msg_and_die("%s", s)
#define bb_perror_nomsg_and_die() bb_perror_msg_and_die("failed")
#define bb_simple_error_msg(s) bb_error_msg("%s", s)
#define isprint_asciionly(c) ((unsigned)((c) - 0x20) <= 0x7e - 0x20)	/* no ++ */
/* Functions: what they are given can have ++ in it */
char *skip_whitespace(const char *s);
char *skip_non_whitespace(const char *s);

char bb_process_escape_sequence(const char **ptr);
char *strcpy_and_process_escape_sequences(char *dst, const char *src);
/* The whole of s has to be a number, or errno is not 0 */
unsigned long long bb_strtoull(const char *s, char **end, int base);
long long bb_strtoll(const char *s, char **end, int base);
#define bb_strtoi(s, end, base) ((int)bb_strtoll(s, end, base))
int xatoi_range(const char *s, int low, int high);
struct suffix_mult { char suffix[4]; unsigned mult; };
extern const struct suffix_mult kMG_suffixes[];
unsigned long xatoul_sfx(const char *s, const struct suffix_mult *suffixes);
unsigned parse_duration_str(char *s);

struct number_state {
	unsigned width, start, inc;
	const char *sep, *empty_str;
	smallint all, nonempty;
};
int print_numbered_lines(struct number_state *ns, const char *name);

typedef struct llist_t { struct llist_t *link; char *data; } llist_t;
void llist_add_to(llist_t **list, void *data);
void *llist_pop(llist_t **list);

int get_signum(const char *name);
#define sleep1() sleep(1)
pid_t xfork(void);
#define xvfork xfork
void daemonize(void);
#define bb_daemonize_or_rexec(flags, argv) daemonize()
void BB_EXECVP_or_die(char **argv) NORETURN;
/* FUZIX has nice() only, which knows no process but its own */
#define PRIO_PROCESS 0
int bb_nice(void);
#define getpriority(what, pid) bb_nice()
int bb_setpriority(int prio);
#define setpriority(what, pid, prio) bb_setpriority(prio)

char *xmalloc_readlink_or_warn(const char *name);
char *xmalloc_realpath_coreutils(const char *name);
char *concat_path_file(const char *path, const char *name);
#define mktemp bb_mktemp
#define mkdtemp bb_mkdtemp
char *mktemp(char *name);
char *mkdtemp(char *name);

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
char *xmemdup(const void *p, size_t n);
unsigned xatou_range(const char *s, unsigned low, unsigned high);
#define itoa(n) xasprintf("%u", (unsigned)(n))
#define utoa(n) xasprintf("%u", (unsigned)(n))
#define strchrnul bb_strchrnul
char *strchrnul(const char *s, int c);
#define strsep bb_strsep
char *strsep(char **s, const char *delim);
char *is_prefixed_with(const char *s, const char *key);
#define last_char_is(s, c) (*(s) && (s)[strlen(s) - 1] == (c))	/* no ++ */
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
#define F_WRLCK 1
#define F_UNLCK 2
#define bb_lock(fd, what, lock) ((void)(lock), 0)

struct passwd *xgetpwnam(const char *name);
struct group *xgetgrnam(const char *name);
#define xuname2uid(name) (xgetpwnam(name)->pw_uid)
#define xgroup2gid(name) (xgetgrnam(name)->gr_gid)
const char *get_shell_name(void);
void die_if_bad_username(const char *name);
int update_passwd(const char *filename, const char *name, const char *data, const char *member);
int remove_home(const char *dir);

/* ---- For patch, stat, tree, shuf, dos2unix, hexdump, xxd, gzip, nc and bc ---- */
#include <dirent.h>
#include <setjmp.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#define ALIGN2
#define ALWAYS_INLINE inline
#define PACKED __attribute__((packed))
#define BB_LITTLE_ENDIAN 1
#define BB_UNALIGNED_MEMACCESS_OK 0
#define SWAP_LE32(x) (x)
#define move_from_unaligned16(v, p) memcpy(&(v), p, 2)
#define move_from_unaligned32(v, p) memcpy(&(v), p, 4)
#define BUILD_BUG_ON(x) _Static_assert(!(x), "size")
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define bool bb_bool
typedef signed char bool;
#define FALSE 0
#define TRUE 1
#define LONE_DASH(s) ((s)[0] == '-' && !(s)[1])
#define SET_PTR_TO_GLOBALS(p) (ptr_to_globals = (void *)(p))
#define ptr_to_globals bb_globals
extern struct globals *bb_globals;
extern char *bb_common_bufsiz1;	/* only the commands that ask for it have it */
#define COMMON_BUFSIZE 1024
void setup_common_bufsiz(void);
#define monotonic_us() ((unsigned)time(NULL) * 1000003u + getpid() * 7919u)
#define bb_msg_read_error "read error"
#define bb_dev_null "/dev/null"
#define fflush_all() fflush(NULL)
#define exit_SUCCESS() exit(0)
#ifndef STDIN_FILENO
#define STDIN_FILENO 0
#endif
#ifndef STDERR_FILENO
#define STDERR_FILENO 2
#endif

#define ENABLE_DOS2UNIX 1
#define ENABLE_UNIX2DOS 1
#define ENABLE_GUNZIP 1
#define ENABLE_ZCAT 1
#define ENABLE_FEATURE_GZIP_LEVELS 1
#define ENABLE_FEATURE_GZIP_DECOMPRESS 1
#define ENABLE_FEATURE_GZIP_LONG_OPTIONS 1
#define ENABLE_FEATURE_GUNZIP_LONG_OPTIONS 1
#define ENABLE_FEATURE_SEAMLESS_Z 0
#define IF_FEATURE_GZIP_DECOMPRESS(...) __VA_ARGS__
#define IF_DESKTOP(...) __VA_ARGS__
#define IF_NOT_DESKTOP(...)
#define CONFIG_GZIP_FAST 0
#define SEAMLESS_COMPRESSION 0
#define ENABLE_FEATURE_STAT_FORMAT 1
#define ENABLE_FEATURE_STAT_FILESYSTEM 0
#define IF_FEATURE_STAT_FORMAT(...) __VA_ARGS__
#define IF_FEATURE_STAT_FILESYSTEM(...)
#define IF_SELINUX(...)
#define ENABLE_BC 1
#define ENABLE_DC 0
#define IF_BC(...) __VA_ARGS__
#define IF_DC(...)
#define ENABLE_FEATURE_DC_BIG 0
#define ENABLE_FEATURE_BC_INTERACTIVE 1
#define ENABLE_FEATURE_BC_LONG_OPTIONS 1
#define IF_FEATURE_BC_INTERACTIVE(...) __VA_ARGS__
#define ENABLE_FEATURE_EDITING 0
#define ENABLE_FEATURE_CLEAN_UP_NOT 1
#define ENABLE_NC_SERVER 1
#define ENABLE_NC_EXTRA 1
#define IF_NC_SERVER(...) __VA_ARGS__
#define IF_NC_EXTRA(...) __VA_ARGS__
#define IF_NOT_NC_SERVER(...)
#define IF_NOT_NC_EXTRA(...)

char *xstrndup(const char *s, int n);
char *xmalloc_reads(int fd, size_t *max);
void *xrealloc_vector_(void *p, unsigned size, unsigned n);
#define xrealloc_vector(p, shift, n) xrealloc_vector_(p, sizeof(*(p)) + ((shift) << 8), n)
unsigned xatou(const char *s);
#define xatoi(s) xatoi_range(s, INT_MIN, INT_MAX)
#define xatoi_positive(s) xatoi_range(s, 0, INT_MAX)
unsigned long long xatoull(const char *s);
unsigned long long xstrtoull_range(const char *s, int base, unsigned long long low, unsigned long long high);
#define xstrtou_range(s, base, low, high) ((unsigned)xstrtoull_range(s, base, low, high))
unsigned long long xstrtoull_range_sfx(const char *s, int base, unsigned long long low, unsigned long long high, const struct suffix_mult *m);
long long xstrtoll(const char *s, int base);
extern const struct suffix_mult bkm_suffixes[];

ssize_t safe_read(int fd, void *p, size_t n);
ssize_t full_read(int fd, void *p, size_t n);
int xopen3(const char *name, int flags, int mode);
#define xopen(name, flags) xopen3(name, flags, 0666)
#define open3_or_warn bb_open3_or_warn
int open3_or_warn(const char *name, int flags, int mode);
int xopen_stdin(const char *name);
FILE *xfopen_for_read(const char *name);
FILE *xfopen_stdin(const char *name);
void xmove_fd(int from, int to);
void xdup2(int from, int to);
int xmkstemp(char *name);
void xunlink(const char *name);
void xrename(const char *from, const char *to);
void xfstat(int fd, struct stat *st, const char *name);
void xchdir(const char *name);
long long bb_copyfd_eof(int from, int to);
#define FILEUTILS_RECUR 1
int bb_make_directory(char *name, long mode, int flags);
#define fdprintf bb_fdprintf
void fdprintf(int fd, const char *f, ...);
char *xmalloc_readlink(const char *name);
#define stpcpy bb_stpcpy
char *stpcpy(char *d, const char *s);
char *bb_mode_string(char buf[12], mode_t mode);
uint32_t *crc32_new_table_le(void);
extern uint32_t *global_crc32_table;
#define global_crc32_new_table_le() ((void)(global_crc32_table = crc32_new_table_le()))
uint32_t crc32_block_endian0(uint32_t v, const void *p, unsigned n, uint32_t *table);

#undef major
#undef minor
#define major(d) ((unsigned)(d) >> 8)
#define minor(d) ((unsigned)(d) & 0xff)
#define ALIGN8
#define ALIGN_PTR
#define ENABLE_HD 1
#define ENABLE_HEXDUMP 1
#define IF_HD(...) __VA_ARGS__
#define OFF_T_MAX ((off_t)0x7FFFFFFF)
#define XATOOFF(s) ((off_t)xstrtoull_range(s, 10, 0, OFF_T_MAX))
void die_if_ferror(FILE *f, const char *name);
#define BB_STRTOOFF(s, end, base) ((off_t)bb_strtoll(s, end, base))
#define NOT_LONE_DASH(s) (!LONE_DASH(s))
#undef MIN
#undef MAX
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ffs bb_ffs
int ffs(int n);
#define uoff_t unsigned long
enum { false = 0, true = 1 };
#define IF_FEATURE_CLEAN_UP(...)
extern smallint bb_got_signal;
void bb_verror_msg(const char *f, va_list ap, const char *none);
#define bb_strtou(s, end, base) ((unsigned)bb_strtoull(s, end, base))

#ifndef SSIZE_MAX
#define SSIZE_MAX INT_MAX
#endif
#define llabs bb_llabs
long long llabs(long long n);
#define IF_NOT_DC(...) __VA_ARGS__
#define BB_VER "1.36.1"
#define GETOPT_RESET() ((void)0)
extern const char bb_hexdigits_upcase[];
extern const int const_int_0;
void record_signo(int n);
#define signal_SA_RESTART_empty_mask signal

/* For nc, in net.c */
#define pollfd bb_pollfd
struct pollfd { int fd; short events, revents; };
#undef POLLIN
#define POLLIN 1
int safe_poll(struct pollfd *f, unsigned n, int wait);
unsigned bb_lookup_port(const char *port, const char *protocol, unsigned standard);
int create_and_bind_stream_or_die(const char *address, int port);
int create_and_connect_stream_or_die(const char *peer, int port);
void xlisten(int fd, int n);
#define close_on_exec_on(fd) fcntl(fd, F_SETFD, FD_CLOEXEC)
#define BB_EXECVP execvp
#include <sys/socket.h>
#ifndef SHUT_WR
#define SHUT_WR 1
#endif

/* ---- For grep, sed, find and diff, in lib3.c ---- */
typedef unsigned char smalluint, recurse_flags_t;
#define alloca __builtin_alloca
#define ALIGN_SUFFIX
#define FIX_ALIASING __attribute__((may_alias))
#define LONE_CHAR(s, c) ((s)[0] == (c) && !(s)[1])
#define NOT_LONE_CHAR(s, c) ((s)[0] != (c) || (s)[1])
#define DOT_OR_DOTDOT(s) ((s)[0] == '.' && (!(s)[1] || ((s)[1] == '.' && !(s)[2])))
#define bb_msg_write_error "write error"
#define fopen_for_read(name) fopen(name, "r")
extern void (*die_func)(void);	/* called before an error ends the program */
int index_in_strings(const char *strings, const char *key);
unsigned isqrt(unsigned long n);
void qsort_string_vector(char **v, unsigned n);
#define ENABLE_FEATURE_FIND_AMIN 1
#define IF_FEATURE_FIND_AMIN(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_ATIME 1
#define IF_FEATURE_FIND_ATIME(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_CMIN 1
#define IF_FEATURE_FIND_CMIN(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_CTIME 1
#define IF_FEATURE_FIND_CTIME(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_DELETE 1
#define IF_FEATURE_FIND_DELETE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_DEPTH 1
#define IF_FEATURE_FIND_DEPTH(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_EMPTY 1
#define IF_FEATURE_FIND_EMPTY(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_EXEC 1
#define IF_FEATURE_FIND_EXEC(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_EXEC_PLUS 1
#define IF_FEATURE_FIND_EXEC_PLUS(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_EXECUTABLE 1
#define IF_FEATURE_FIND_EXECUTABLE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_GROUP 1
#define IF_FEATURE_FIND_GROUP(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_INUM 1
#define IF_FEATURE_FIND_INUM(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_LINKS 1
#define IF_FEATURE_FIND_LINKS(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_MAXDEPTH 1
#define IF_FEATURE_FIND_MAXDEPTH(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_MMIN 1
#define IF_FEATURE_FIND_MMIN(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_MTIME 1
#define IF_FEATURE_FIND_MTIME(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_NEWER 1
#define IF_FEATURE_FIND_NEWER(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_NOT 1
#define IF_FEATURE_FIND_NOT(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_PAREN 1
#define IF_FEATURE_FIND_PAREN(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_PATH 1
#define IF_FEATURE_FIND_PATH(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_PERM 1
#define IF_FEATURE_FIND_PERM(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_PRINT0 1
#define IF_FEATURE_FIND_PRINT0(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_PRUNE 1
#define IF_FEATURE_FIND_PRUNE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_QUIT 1
#define IF_FEATURE_FIND_QUIT(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_REGEX 1
#define IF_FEATURE_FIND_REGEX(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_SAMEFILE 1
#define IF_FEATURE_FIND_SAMEFILE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_SIZE 1
#define IF_FEATURE_FIND_SIZE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_TYPE 1
#define IF_FEATURE_FIND_TYPE(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_USER 1
#define IF_FEATURE_FIND_USER(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_XDEV 1
#define IF_FEATURE_FIND_XDEV(...) __VA_ARGS__
#define ENABLE_FEATURE_FIND_CONTEXT 0
#define IF_FEATURE_FIND_CONTEXT(...)
#define IF_NOT_FEATURE_FIND_MAXDEPTH(...)
#define ENABLE_USE_PORTABLE_CODE 1
#define ENABLE_EGREP 1
#define ENABLE_FGREP 1
#define ENABLE_FEATURE_GREP_CONTEXT 1
#define IF_FEATURE_GREP_CONTEXT(...) __VA_ARGS__
#define ENABLE_EXTRA_COMPAT 0
#define IF_EXTRA_COMPAT(...)
#define ENABLE_FEATURE_DIFF_DIR 1
#define ENABLE_FEATURE_DIFF_LONG_OPTIONS 1

#include <regex.h>
#include <fnmatch.h>
extern const char bb_msg_requires_arg[], bb_msg_invalid_arg_to[];
void llist_add_to_end(llist_t **list, void *data);
void llist_free(llist_t *n, void (*freeit)(void *data));
unsigned count_strstr(const char *s, const char *sub);
char *xmalloc_substitute_string(const char *s, int count, const char *sub, const char *by);
const char *bb_basename(const char *name);
void xregcomp(regex_t *re, const char *s, int flags);
void xstat(const char *name, struct stat *st);
off_t xlseek(int fd, off_t where, int from);
FILE *xfopen_for_write(const char *name);
char *bb_get_chunk_from_file(FILE *f, size_t *end);
int spawn_and_wait(char **argv);
int bb_parse_mode(const char *s, unsigned mode);
#define bb_arg_max() 4096	/* see args_read() in syscall_execelf32.c */
#define xatoul(s) xatoul_sfx(s, NULL)
#define open_or_warn(name, flags) open3_or_warn(name, flags, 0666)

#define SKIP 2
enum {
	ACTION_RECURSE = 1, ACTION_FOLLOWLINKS = 2, ACTION_FOLLOWLINKS_L0 = 4,
	ACTION_DEPTHFIRST = 8, ACTION_QUIET = 16, ACTION_DANGLING_OK = 32
};
typedef struct recursive_state {
	unsigned flags;
	unsigned depth;
	void *userData;
	int (*fileAction)(struct recursive_state *state, const char *name, struct stat *st);
	int (*dirAction)(struct recursive_state *state, const char *name, struct stat *st);
} recursive_state_t;
int recursive_action(const char *name, unsigned flags,
	int (*file)(struct recursive_state *, const char *, struct stat *),
	int (*dir)(struct recursive_state *, const char *, struct stat *), void *data);

/* What the commands of applets.h are */
#define APPLET(name) int name##_main(int argc, char **argv);
#define NAME(name, main, usage)
#include "applets.h"
#undef APPLET
#undef NAME
#endif
