#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <errno.h>

int alphasort(struct dirent **a, struct dirent **b)
{
	return strcmp((*a)->d_name, (*b)->d_name);
}

int scandir(const char *dir, struct dirent ***list, __dir_select_fn_t want, __dir_compar_fn_t cmp)
{
	DIR *d = opendir(dir);
	struct dirent *e, **v = NULL, **nv;
	int n = 0, room = 0;

	if (d == NULL)
		return -1;
	while ((e = readdir(d)) != NULL) {
		if (want && !want(e))
			continue;
		if (n == room) {
			room = room ? 2 * room : 16;
			nv = realloc(v, room * sizeof(*v));
			if (nv == NULL)
				goto nomem;
			v = nv;
		}
		if ((v[n] = malloc(sizeof(**v))) == NULL)
			goto nomem;
		memcpy(v[n++], e, sizeof(**v));
	}
	closedir(d);
	if (cmp && n)
		qsort(v, n, sizeof(*v), (void *)cmp);
	if (v == NULL && (v = malloc(sizeof(*v))) == NULL)
		return -1;
	*list = v;
	return n;
nomem:
	while (n)
		free(v[--n]);
	free(v);
	closedir(d);
	errno = ENOMEM;
	return -1;
}
