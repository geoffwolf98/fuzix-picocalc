#include "two.h"
extern int shared;
const char *name = "from the other file";
static int only(void) { return 2; }
void move(struct point *p, int by) { p->x += by; p->y += by; shared += only(); }
