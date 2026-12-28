/* mktime() is the other way round from localtime(), also where the clock changes. The
   library counts to the east: TZ=CET+01 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef ON_PC
#define ZONE(east, west) west
#else
#define ZONE(east, west) east
#endif

int main(int argc, char *argv[])
{
	static char *zone[] = { ZONE("TZ=GMT0", "TZ=GMT0"), ZONE("TZ=CET+1CEST+2,M3.5.0/2,M10.5.0/3", "TZ=CET-1CEST-2,M3.5.0/2,M10.5.0/3"), ZONE("TZ=XST-9:30", "TZ=XST+9:30"), ZONE("TZ=AES+10AED+11,M10.1.0/2,M4.1.0/3", "TZ=AES-10AED-11,M10.1.0/2,M4.1.0/3"), ZONE("TZ=JUL+01JUS+02,J88/2,J300/3", "TZ=JUL-01JUS-02,J88/2,J300/3") };
	struct tm t, u;
	char b[100];
	int i, bad = 0, n = 0;
	time_t v, w;

	putenv(zone[atoi(argv[1])]);
	for (i = 0; i < 6000; i++) {
		v = 1700000000 + (time_t)i * 7919;
		localtime_r(&v, &t);
		u = t; w = mktime(&u);
		n++;
		/* The hour that is there twice */
		if (w != v && !(argv[1][0] != '0' && argv[1][0] != '2' && (w - v == 3600 || v - w == 3600))) {
			if (bad++ < 5) printf("%ld is %ld: %s", (long)v, (long)w, asctime(&t));
		}
	}
	/* Against the same zone of this computer, which counts to the west */
	for (i = 0; i < 400; i++) {
		v = 1700000000 + (time_t)i * 86400 * 5 / 3; localtime_r(&v, &t); strftime(b, sizeof(b), "%Y-%m-%d %H:%M:%S %j %Z", &t); printf("%s\n", b);
	}
	for (i = -90; i < 90; i++) {	/* around the changes */
		static long at[] = { 1711846800, 1729990800, 1712419200, 1728144000, 1711674000, 1730077200 };
		int j;
		for (j = 0; j < 6; j++) { v = at[j] + i * 119; localtime_r(&v, &t); strftime(b, sizeof(b), "%d %H:%M:%S %Z", &t); printf("%s;", b); }
		puts("");
	}
	v = 1784000000; localtime_r(&v, &t); strftime(b, sizeof(b), "%z %Z %H", &t);
	printf("zone %s: %d, %d bad, %s\n", argv[1], n, bad, b);
	return bad != 0;
}
