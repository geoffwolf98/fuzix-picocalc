/* What Dropbear expects of a system and FUZIX does not have */
#ifndef PORT_H
#define PORT_H
#ifdef __arm__
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <signal.h>
#include <sys/select.h>
typedef uint8_t u_int8_t;
typedef uint16_t u_int16_t;
typedef uint32_t u_int32_t;
extern char *crypt(char *, char *);
#define AF_UNSPEC 0
#define AF_UNIX 100
#define AF_MAX 101
#define PF_UNSPEC 0
#define PF_UNIX AF_UNIX
#define SOL_SOCKET 1
#define SO_REUSEADDR 2
#define SO_ERROR 4
#define TCP_NODELAY 1
#ifndef SHUT_RD
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2
#endif
#define UIO_MAXIOV 8
#define IOV_MAX 8
struct iovec { void *iov_base; size_t iov_len; };
extern ssize_t writev(int fd, const struct iovec *v, int n);
struct sigaction { void (*sa_handler)(int); int sa_flags; sigset_t sa_mask; };
#define SA_NOCLDSTOP 0
#define SA_RESTART 0
extern int sigemptyset(sigset_t *);
extern int sigaction(int sig, const struct sigaction *n, struct sigaction *old);
extern int getsockopt(int fd, int l, int o, void *v, socklen_t *n);
extern int setsockopt(int fd, int l, int o, const void *v, socklen_t n);
extern char *ssh_getpass(char *);
#define getpass ssh_getpass
struct passwd;
extern struct passwd *fuzix_account(const char *);
extern int fuzix_pty(int *, int *, char *, int);
#define GRND_NONBLOCK 1
extern ssize_t getrandom(void *, size_t, unsigned);
#define RLIMIT_CORE 0
struct servent { int s_port; };
struct rlimit { long rlim_cur, rlim_max; };
extern int setrlimit(int, const struct rlimit *);
extern struct servent *getservbyname(const char *, const char *);
#endif
/* A kernel without CONFIG_LEVEL_2 has neither setsid() nor groups besides the main one.
   setpgrp() is all that is needed: the next terminal opened is ours, with its Ctrl-C */
#include <unistd.h>
#define setsid() setpgrp()
extern int fuzix_initgroups(const char *name, gid_t gid);
#define initgroups fuzix_initgroups

#endif
