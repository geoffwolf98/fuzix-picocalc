/* Lists that go both ways: next, then previous, at the start of each */
#include <stddef.h>
#include <search.h>

struct link {
	struct link *next, *prev;
};

void insque(void *element, void *after)
{
	struct link *e = element, *a = after;

	e->prev = a;
	e->next = a ? a->next : NULL;
	if (a)
		a->next = e;
	if (e->next)
		e->next->prev = e;
}

void remque(void *element)
{
	struct link *e = element;

	if (e->next)
		e->next->prev = e->prev;
	if (e->prev)
		e->prev->next = e->next;
}
