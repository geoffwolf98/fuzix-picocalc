/* What BBC BASIC expects and the FUZIX library does not have */
#ifndef PORT_H
#define PORT_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* The library's has no long long */
extern int lua_snprintf(char *to, size_t size, const char *f, ...);
#define sprintf(to, ...) lua_snprintf(to, 400, __VA_ARGS__)
typedef int timer_t;
/* Without these the compiler takes the result to be an int: INT(3.7) was 0 */
extern long double floorl(long double), truncl(long double);
extern long long llabs(long long);
extern int remove(const char *);
extern void trap(void);
#endif
