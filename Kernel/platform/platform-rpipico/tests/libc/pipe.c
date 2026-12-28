/* Piped input has to survive fflush(NULL), and a count of bytes can be 32768 and more */
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

int main(void)
{
	char line[80];
	int n = 0;
	ssize_t big = 40000;

	while (fgets(line, sizeof(line), stdin)) {
		fflush(NULL);
		n += line[0] - '0';
	}
	printf("%d %s\n", n, big == 40000 && (ssize_t)-1 < 0 ? "good" : "bad");
	return !(n == 15 && big == 40000);
}
