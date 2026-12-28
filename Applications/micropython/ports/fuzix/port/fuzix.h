#include "py/mpprint.h"
extern const mp_print_t mp_stderr_print;
#define PYTHON_STACK	28672	/* as the Makefile says */
extern void fuzix_tty(int on);
extern void fuzix_start(void);
extern void fuzix_end(void);
