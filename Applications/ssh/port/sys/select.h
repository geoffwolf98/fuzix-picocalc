#ifndef PORT_SELECT_H
#define PORT_SELECT_H
#include <stdint.h>
#include <sys/types.h>
#include <sys/time.h>
#ifndef FD_SETSIZE
#define FD_SETSIZE 16
#endif
typedef struct { uint16_t bits; } fd_set;
#define FD_ZERO(s) ((s)->bits = 0)
#define FD_SET(n, s) ((s)->bits |= 1 << (n))
#define FD_CLR(n, s) ((s)->bits &= ~(1 << (n)))
#define FD_ISSET(n, s) ((s)->bits >> (n) & 1)
extern int select(int n, fd_set *r, fd_set *w, fd_set *x, struct timeval *t);
#endif
