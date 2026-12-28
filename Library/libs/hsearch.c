/* One table of names that only grows */
#include <stdlib.h>
#include <string.h>
#include <search.h>
#include <errno.h>

static ENTRY *table;
static unsigned size, used;

int hcreate(unsigned n)
{
	unsigned want = 8;

	/* One place is always empty: it ends every search */
	while (want <= n + n / 4 && want < 0x4000000)
		want *= 2;
	hdestroy();
	table = calloc(want, sizeof(ENTRY));
	if (table == NULL)
		return 0;
	size = want;
	return 1;
}

void hdestroy(void)
{
	free(table);
	table = NULL;
	size = used = 0;
}

ENTRY *hsearch(ENTRY item, ACTION action)
{
	unsigned h = 0;
	const char *p;

	if (table) {
		for (p = item.key; *p; p++)
			h = h * 31 + (unsigned char)*p;
		for (h &= size - 1; table[h].key; h = (h + 1) & (size - 1))
			if (!strcmp(table[h].key, item.key))
				return table + h;
		if (action == ENTER && used + 1 < size) {
			used++;
			table[h] = item;
			return table + h;
		}
	}
	errno = action == FIND ? ESRCH : ENOMEM;
	return NULL;
}
