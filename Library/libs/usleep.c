/* usleep.c
 */
#include <unistd.h>
#include <stdlib.h>
#include <signal.h>
#include <syscalls.h>

int usleep(useconds_t us)
{
	unsigned long t = us / 100000UL;

	if (us == 0)
		return 0;
	/* Not less than was asked for. And 0 would sleep until a signal comes */
	if (us % 100000UL)
		t++;
	return _pause(t);
}
