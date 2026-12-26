/* What the shell needs to run on this computer. Its memory ends exactly where
   it asked for, as on FUZIX, and what comes after that is not empty */
#include <stdint.h>
#include <string.h>
#include <unistd.h>
static char area[4 << 20] __attribute__((aligned(16)));
static char *end = area + 64;
void *fz_sbrk(intptr_t n)
{
	char *old = end;
	if (end + n > area + sizeof area - 65536 || end + n < area) return (void *)-1;
	end += n;
	return old;
}
__attribute__((constructor)) static void junk(void) { memset(area, 0x55, sizeof area); }
int _getdirent(int fd, void *p, int n) { return 0; }
int fz_getpid(void) { return getpid() % 30000 + 1; }
