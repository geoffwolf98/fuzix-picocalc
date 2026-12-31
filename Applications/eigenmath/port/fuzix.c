/*
 * Eigenmath on FUZIX: what the system has to do for it. The rest is src/eigenmath.c,
 * where each change is between #ifdef FUZIX and #endif. draw() is in draw.c.
 */
#include <signal.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <readline/readline.h>
#include "../src/eigenmath.c"
#include "../../../Kernel/platform/platform-rpipico/pico_ioctl.h"

int quiet;			/* say nothing when something can not be calculated */
static char *stack_top;
static int ascii = -1;

/* What variables were before a function used them for itself. Without this they would
 * keep that value when it is stopped. note[] has the places in stack[] */
#define NOTES 500
static short note[NOTES];
static int notes, keep;

void save_noted(void)
{
	if (notes == NOTES)
		stopf("too many functions in each other");
	note[notes++] = tos;
}

void restore_noted(void)
{
	if (notes)
		notes--;
}

void restore_all(int n)
{
	struct atom **p;

	if (n < keep)
		n = keep;
	while (notes > n) {
		p = stack + note[--notes];
		if (p + 3 <= stack + tos)
			set_symbol(p[0], p[1], p[2]);
	}
}

/* A program that uses more stack than it has is ended by the kernel */
void check_stack(void)
{
	char here;

	if (stack_top - &here > STACKROOM - 4096)
		stopf("too deep, possibly a function or symbol that uses itself");
}

void no_memory(void)
{
	static int inside;

	if (inside) {
		inside = 0;
		restore_all(0);
		longjmp(jmpbuf, 1);
	}
	inside = 1;
	restore_all(0);
	if (!drawing)
		tos = 0;
	gc();
	drawing |= drawing ? 2 : 0;	/* the picture can not go on */
	if (!quiet)
		fputs("Stop: out of memory\n", stdout);
	inside = 0;
	longjmp(jmpbuf, 1);
}

/* The screen of the PicoCalc has no mathematical characters. Files get none either */
int plain(void)
{
	if (ascii == -1)
		ascii = !isatty(1) || ioctl(1, PICOIOC_DRAW, NULL) != -1;
	return ascii;
}

/* Of the screen, or 0 if it is none */
int columns(void)
{
	struct winsize w;

	if (!isatty(1) || ioctl(1, TIOCGWINSZ, &w) == -1 || w.ws_col < 20)
		return 0;
	return w.ws_col - 1;
}

void display(void)
{
	fmt();
}

void printbuf(char *s, int color)
{
	fputs(s, stdout);
}

#include "draw.c"

static void on_int(int n)
{
	signal(SIGINT, on_int);
	interrupt = 1;
}

static void go(char *buf)
{
	notes = keep = quiet = 0;
	run(buf);
	draw_end();
	fflush(stdout);
}

static int run_file(char *name)
{
	char *buf = readfile(name);

	if (!buf) {
		fprintf(stderr, "eigenmath: cannot read %s\n", name);
		return 1;
	}
	go(buf);
	free(buf);
	return 0;
}

int main(int argc, char *argv[])
{
	static char line[1000], history[2000];
	int i, c, n;
	char top;

	stack_top = &top;
	while ((c = getopt(argc, argv, "a")) != -1) {
		if (c != 'a') {
			fputs("eigenmath [-a] [file...]\n", stderr);
			return 1;
		}
		ascii = 1;
	}
	signal(SIGINT, on_int);
	for (i = optind; i < argc; i++)
		if (run_file(argv[i]))
			return 1;
	if (!isatty(0)) {
		if (optind == argc)
			while (fgets(line, sizeof(line), stdin))
				go(line);
		return 0;
	}
	if (optind == argc)
		puts("Eigenmath. Try: d(sin(x)^2)  draw(sin(x))\nCtrl+D ends it");
	rl_hinit(history, sizeof(history));
	for (;;) {
		fflush(stdout);
		n = rl_edit(0, 1, "? ", line, sizeof(line) - 1);
		if (n == -1)
			return 0;
		if (n <= 0)
			continue;
		line[n] = 0;
		go(line);
	}
}
