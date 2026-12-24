/* loader: shut down cleanly and go to the menu of the multi-boot loader */
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "../pico_ioctl.h"

static const char err[] = "loader: not permitted, or not supported by this kernel\n";
static const char err2[] = "loader: cannot run /bin/reboot\n";

int main(int argc, char *argv[])
{
	int fd = open("/dev/sys", O_RDONLY);

	if (fd == -1 || ioctl(fd, PICOIOC_LOADER) != 0) {
		write(2, err, sizeof(err) - 1);
		return 1;
	}
	close(fd);
	/* The usual clean reboot, through init and /etc/rc.reboot */
	execl("/bin/reboot", "reboot", NULL);
	write(2, err2, sizeof(err2) - 1);
	return 1;
}
