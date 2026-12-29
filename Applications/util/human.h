/* Sizes for people, for the -h of ls, du and df: 512, 1.5K, 24M. Rounded up,
   as other systems do. n is in units of the first letter of unit. */
static char *human(unsigned long n, const char *unit)
{
	static char b[16];
	unsigned rest = 0, tenths;

	while (n >= 1024 && unit[1]) {
		rest = (n % 1024) | (rest != 0);
		n /= 1024;
		unit++;
		/* 1023.5K is 1.0M and not 1024K */
		if (n == 1023 && rest && unit[1]) {
			n = 1024;
			rest = 0;
		}
	}
	tenths = (rest * 10 + 1023) / 1024;
	if (tenths == 10) {
		tenths = 0;
		n++;
	}
	if (n >= 10 && tenths) {
		tenths = 0;
		n++;
	}
	if (*unit == ' ')
		sprintf(b, "%lu", n);
	else if (n < 10)
		sprintf(b, "%lu.%u%c", n, tenths, *unit);
	else
		sprintf(b, "%lu%c", n, *unit);
	return b;
}
