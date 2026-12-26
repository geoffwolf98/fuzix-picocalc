#include <errno.h>
#include <unistd.h>
#include "py/obj.h"

extern void mp_hal_set_interrupt_char(char c);
extern void fuzix_flush(void);
extern int fuzix_input(vstr_t *line, const char *prompt);
#define mp_hal_readline fuzix_input

/* A signal ends a system call: see to it, and try again */
#define MP_HAL_RETRY_SYSCALL(ret, syscall, raise) { \
	for (;;) { \
		ret = syscall; \
		if (ret == -1) { \
			int err = errno; \
			if (err == EINTR) { \
				mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS); \
				continue; \
			} \
			raise; \
		} \
		break; \
	} \
}
