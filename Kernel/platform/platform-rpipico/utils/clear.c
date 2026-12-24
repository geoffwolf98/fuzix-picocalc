/* clear, cls: clear the screen and make sure the cursor shows */
#include <unistd.h>

int main(int argc, char *argv[])
{
	/* ANSI: the LCD understands it, and so do terminals on USB */
	write(1, "\033[H\033[J\033[?25h", 12);
	return 0;
}
