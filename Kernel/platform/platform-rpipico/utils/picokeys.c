/* picokeys: the special keys of the PicoCalc, see sysrq.c and lcdspi.c */
#include <unistd.h>
#include <string.h>

static const char text[] =
"Special keys on the PicoCalc's own keyboard\n"
"\n"
"Ctrl+F1, Ctrl+F2      first or second screen\n"
"Shift+Up, Shift+Down  page up and down in less and vi\n"
"Ctrl+C                stop the program\n"
"\n"
"When something is stuck: hold for a second\n"
"\n"
"Ctrl+Shift+F1  kill the program in front\n"
"Ctrl+Shift+F2  show what FUZIX is doing\n"
"Ctrl+Shift+F3  save everything to the card\n"
"Ctrl+Shift+F5  let go, then Y: save and restart\n"
"               held 5 seconds: restart, NOT saved\n"
"\n"
"Shift+F1 to Shift+F5 are F6 to F10 on the keys.\n";

int main(int argc, char *argv[])
{
	return write(1, text, sizeof(text) - 1) != sizeof(text) - 1;
}
