/* For run.py with SMALL=1: no room for a copy of a large screen */
#include <stdlib.h>
static inline void *small_malloc(size_t n) { return n > 2400 ? NULL : malloc(n); }
#define malloc small_malloc
