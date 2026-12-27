/* Flowers of lines. Make it with: cc -o rose /usr/lib/graph/rose.c -lgraph -lm
 * Any key goes to the next one, q ends it */
#include <stdio.h>
#include <math.h>
#include <termios.h>
#include <unistd.h>
#include <graph.h>

int main(void)
{
	struct termios was, now;
	int n, i, x = 0, y = 0, px, py;
	char key = 0;
	double a, r;

	if (g_open(320, 320)) {
		perror("no picture");
		return 1;
	}
	tcgetattr(0, &was);
	now = was;
	now.c_lflag &= ~(ICANON | ECHO);
	now.c_cc[VMIN] = 0;
	now.c_cc[VTIME] = 5;
	tcsetattr(0, TCSANOW, &now);
	for (n = 2; key != 'q'; n = n % 9 + 1) {
		g_clear(0);
		g_colour(15);
		g_text(4, 4, "q ends it");
		for (i = 0; i <= 360; i++) {
			a = i * n * 3.14159265 / 180;
			r = 150 * sin(a * (n + 1) / n);
			px = x;
			py = y;
			x = 160 + r * cos(a / n);
			y = 160 + r * sin(a / n);
			g_colour(9 + i / 52);
			if (i)
				g_line(px, py, x, y);
		}
		/* Now and then again: the other screen may have been on show */
		do {
			g_show();
			i = read(0, &key, 1);
		} while (i == 0 || i == -1);
	}
	tcsetattr(0, TCSANOW, &was);
	g_close();
	return 0;
}
