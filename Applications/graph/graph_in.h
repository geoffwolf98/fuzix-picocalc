/* What BBC BASIC needs more of graph.c */
extern struct graph {
	unsigned char *pixels;		/* two in a byte, the left one is high */
	unsigned short *rows;		/* what has changed: from, and to but not with it */
	short *edges;			/* room for the sides of a shape, and to fill */
	int w, h, wide;			/* wide: each pixel is two on the screen */
	int x1, y1, x2, y2;		/* the window, with x2 and y2 */
	int colour, action;
	int top;			/* first row on the display */
	int changed;
	int fd;				/* the terminal to draw on. Not 1: the program is on another */
	volatile signed char again;	/* all of it has to be sent */
	unsigned char palette[48];
} g_;
extern const unsigned char *const g_font8, *const g_font4;

#define G_STRIDE 160
int g_open2(int w, int h, int wide);
void g_all(void);
void g_span(int x1, int x2, int y);
void g_row_colour(int x1, int x2, int y, int colour);
void g_lines(int x1, int y1, int x2, int y2, int skip, int dots);
void g_shape(const int *xy, int n);
void g_ellipse2(int x, int y, int a, int b, int shear, int filled);
void g_arc(int x, int y, int sx, int sy, int ex, int ey, int what);
void g_flood(int x, int y, int colour, int until);
#define G_ARC 0
#define G_SEGMENT 1
#define G_SECTOR 2
