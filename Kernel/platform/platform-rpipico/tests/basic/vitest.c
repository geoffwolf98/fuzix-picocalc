/* Instead of vi in the test: shows the text, and puts edit1, edit2... in its place */
#include <stdio.h>
#include <unistd.h>
int vitest(const char *name)
{
	static int n; char from[16]; int c; FILE *a, *b;
	printf("\r\n<<<\r\n"); a = fopen(name, "r"); while ((c = getc(a)) != EOF) putchar(c); fclose(a); printf(">>>\r\n"); fflush(stdout);
	sprintf(from, "edit%d", ++n);
	if ((a = fopen(from, "r"))) { b = fopen(name, "w"); while ((c = getc(a)) != EOF) putc(c, b); fclose(a); fclose(b); }
	return 0;
}
