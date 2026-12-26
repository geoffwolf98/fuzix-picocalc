/* What MicroPython expects of a system and FUZIX does not have */
#ifndef PORT_H
#define PORT_H
#ifndef __ASSEMBLER__
#include <types.h>
#include <limits.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
/* That of FUZIX is for 16 bits */
#define MP_SSIZE_MAX	0x7fffffff
#include <errno.h>
#include <float.h>
#ifndef ECONNABORTED
#define ECONNABORTED	103
#endif
typedef double double_t;
#include <math.h>
#undef NAN
#define NAN	__builtin_nanf("")
#undef FLT_EVAL_METHOD
#define FLT_EVAL_METHOD	0
#ifndef DBL_EPSILON
#define DBL_EPSILON	2.22044604925031308085e-16
#endif
/* From lib/libm_dbl */
extern double acosh(double), asinh(double), atanh(double), erf(double), erfc(double), tgamma(double), lgamma(double);
extern double expm1(double), log1p(double), nearbyint(double), copysign(double, double), trunc(double);
#ifndef DT_DIR
#define DT_DIR		4
#define DT_REG		8
#endif
#endif
#endif
