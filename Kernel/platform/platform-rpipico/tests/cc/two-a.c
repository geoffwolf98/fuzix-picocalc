/* Two files in one program */
#include <stdio.h>
#include "two.h"
struct point here = { 3, -4 };
static int only(void) { return 1; }
int shared;
int main(void)
{
	shared = only();
	move(&here, 10);
	printf("%d %d %d %s\n", here.x, here.y, shared, name);
	return shared == 3 ? 0 : 1;
}
