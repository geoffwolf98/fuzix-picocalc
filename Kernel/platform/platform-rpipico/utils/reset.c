/* reset, tset: put the terminal right after a program that left it in a mess.
 * The keys (echo, whole lines, Ctrl+C) as init sets them, and the screen: the cursor
 * shows, plain letters. reset clears the screen as well, tset leaves what is on it.
 * Not "stty sane": that has Ctrl+C on another key. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>

/* A PC does all of this. The LCD takes what it knows and skips the rest: ESC c is a
   colour there, but the ESC behind it starts the next one */
static const char all[] = "\033c\033[?25h\033[m\033(B\033[H\033[J";
static const char some[] = "\033[!p\033[?25h\033[m\033(B";

int main(int argc, char *argv[])
{
	const char *name = strrchr(argv[0], '/');
	struct termios t;
	unsigned char erase;
	int fd;

	name = name ? name + 1 : argv[0];
	if (argc > 1) {
		fprintf(stderr, "usage: %s\n", name);
		return 1;
	}
	for (fd = 2; fd >= 0 && tcgetattr(fd, &t); fd--);
	if (fd < 0) {
		fprintf(stderr, "%s: not a terminal\n", name);
		return 1;
	}
	t.c_iflag = BRKINT | ICRNL;
	t.c_oflag = OPOST | ONLCR;
	t.c_cflag = (t.c_cflag & ~(CSIZE | PARENB)) | CS8 | CREAD;
	t.c_lflag = ISIG | ICANON | ECHO | ECHOE | ECHOK | IEXTEN;
	/* Backspace: over ssh it is what the other side said, if that can be one */
	erase = t.c_cc[VERASE];
	if (erase != '\b' && erase != 127)
		erase = '\b';
	memset(t.c_cc, 0, sizeof(t.c_cc));
	t.c_cc[VEOF] = 'D' & 31;	/* the place of VMIN too */
	t.c_cc[VERASE] = erase;
	t.c_cc[VINTR] = 'C' & 31;
	t.c_cc[VKILL] = 'U' & 31;
	t.c_cc[VQUIT] = '\\' & 31;
	t.c_cc[VSTART] = 'Q' & 31;
	t.c_cc[VSTOP] = 'S' & 31;
	t.c_cc[VSUSP] = 'Z' & 31;
	t.c_cc[VLNEXT] = 'V' & 31;
	t.c_cc[VDISCARD] = 'O' & 31;
	if (tcsetattr(fd, TCSANOW, &t)) {
		perror(name);
		return 1;
	}
	if (strcmp(name, "tset"))
		write(fd, all, sizeof(all) - 1);
	else
		write(fd, some, sizeof(some) - 1);
	return 0;
}
