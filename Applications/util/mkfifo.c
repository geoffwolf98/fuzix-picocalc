#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>

int main (int argc, char *argv[])
{
	unsigned short newmode;
	int i,er=0;
	char *end;
	
	newmode = 0666 & ~umask(0);
	i = 1;
	if (argc > 2 && strcmp(argv[1], "-m") == 0) {
		newmode = strtol(argv[2], &end, 8);
		if (*end || end == argv[2] || newmode > 07777) {
			write(STDERR_FILENO, "mkfifo: -m wants a number such as 644\n", 38);
			return 1;
		}
		i = 3;
	}
	if (i >= argc) {
		write(STDERR_FILENO, "usage: mkfifo [-m mode] name ...\n", 33);
		return 1;
	}
	for(;i<argc;i++)
	{
		if (mkfifo (argv[i],newmode)) {
			write(STDERR_FILENO,"mkfifo: cannot make fifo ",25);
			write(STDERR_FILENO,argv[i],strlen(argv[i]));
			write(STDERR_FILENO,"\n",1);
			er|=1;
		}
	}
	return er;
}
