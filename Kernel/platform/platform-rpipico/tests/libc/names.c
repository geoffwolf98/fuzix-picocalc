#include <stdio.h>
#include <string.h>

char *fz_dirname(char *p);
char *fz_basename(char *p);

static const char *const t[][3] = {
	/* path, dirname, basename (0: not asked, ours keeps to the simple cases) */
	{"/etc/dropbear/key", "/etc/dropbear", "key"}, {"/etc/key", "/etc", "key"},
	{"/key", "/", "key"}, {"key", ".", "key"}, {"k", ".", "k"}, {"a/b", "a", "b"},
	{"./key", ".", "key"}, {"../key", "..", "key"}, {"/", "/", 0},
	{"foo/", ".", 0}, {"/foo/", "/", 0}, {"/a/b/", "/a", 0}, {"a/b//", "a", 0}, {"", ".", ""},
};

int main(void)
{
	char b[64], *r;
	int bad = 0, n = 0;
	unsigned i;

	for (i = 0; i < sizeof(t) / sizeof(*t); i++) {
		strcpy(b, t[i][0]);
		r = fz_dirname(b);
		n++;
		if (strcmp(r, t[i][1]))
			bad++, printf("dirname(\"%s\") is \"%s\", not \"%s\"\n", t[i][0], r, t[i][1]);
		if (!t[i][2])
			continue;
		strcpy(b, t[i][0]);
		r = fz_basename(b);
		n++;
		if (strcmp(r, t[i][2]))
			bad++, printf("basename(\"%s\") is \"%s\", not \"%s\"\n", t[i][0], r, t[i][2]);
	}
	printf("%d checks, %d bad\n", n, bad);
	return bad != 0;
}
