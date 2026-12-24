/* dmesg: show the kernel message log */
#include <fcntl.h>
#include <unistd.h>

static char buf[256];
static const char err[] = "dmesg: cannot read /dev/klog\n";

int main(int argc, char *argv[])
{
	int n = -1;
	int fd = open("/dev/klog", O_RDONLY);

	if (fd != -1)
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			write(1, buf, n);
	if (n < 0) {
		write(2, err, sizeof(err) - 1);
		return 1;
	}
	return 0;
}
