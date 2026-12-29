/* The kernel has only setuid() and setgid(). For one who is 0 now they set the real and the
 * effective number, for others only the effective one. What cannot be done with that is an
 * error, and never something else than what was asked for */
#include <unistd.h>
#include <errno.h>

static int check(int real, int now, int to_real, int to)
{
	if (to == -1)
		to = now;
	if (to_real == -1)
		to_real = real;
	if (to == now && to_real == real)
		return 0;
	if ((now == 0 ? to : real) != to_real) {
		errno = EINVAL;
		return -1;
	}
	return 1;
}

int setreuid(uid_t r, uid_t e)
{
	int to = e == (uid_t)-1 ? -1 : e;
	int n = check(getuid(), geteuid(), r == (uid_t)-1 ? -1 : r, to);

	return n == 1 ? setuid(to == -1 ? geteuid() : e) : n;
}

int setregid(gid_t r, gid_t e)
{
	int to = e == (gid_t)-1 ? -1 : e;
	int n = check(getgid(), getegid(), r == (gid_t)-1 ? -1 : r, to);

	return n == 1 ? setgid(to == -1 ? getegid() : e) : n;
}

int seteuid(uid_t e)
{
	return setreuid(-1, e);
}

int setegid(gid_t e)
{
	return setregid(-1, e);
}
