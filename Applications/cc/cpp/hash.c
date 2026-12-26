
#include <stdio.h>
#ifdef __STDC__
#include <stdlib.h>
#include <string.h>
#else
#include <malloc.h>
#endif
#include <unistd.h>
#include <stdint.h>
#include <fcntl.h>
#include "cc.h"

/*
 * Two functions:
 * char * set_entry(char * name, void * value);
 *        returns a pointer to the copy of the name;
 *
 * void * read_entry(char * name);
 *        returns the value;
 */

#define register

struct hashentry {
	struct hashentry *next;
	unsigned size;			/* Size */
	struct define_item *d;		/* Block of data */
	char word[1];
};

#define HASHSIZE	256

static struct hashentry *hashtable[HASHSIZE];
int hashsize = 0xFF;		/* 2^X -1 */
int hashcount = 0;

static int hashvalue(char *word);

struct define_item *read_entry(char *word)
{
	unsigned hash_val;
	register struct hashentry *hashline;
	hash_val = hashvalue(word);

	hashline = hashtable[hash_val];

	for (; hashline; hashline = hashline->next) {
		if (word[0] != hashline->word[0])
			continue;
		if (strcmp(word, hashline->word))
			continue;
		hashline->d->flags |= F_BUSY;
		return hashline->d;
	}
	return 0;
}

void unlock_entry(struct define_item *d)
{
	if (d)
		d->flags &= ~F_BUSY;
}

char *set_entry(char *word, struct define_item *d, unsigned size)
{
	unsigned hash_val;
	register struct hashentry *hashline, *prev;
	hash_val = hashvalue(word);

	hashline = hashtable[hash_val];

	for (prev = 0; hashline; prev = hashline, hashline = hashline->next) {
		if (word[0] != hashline->word[0])
			continue;
		if (strcmp(word, hashline->word))
			continue;
		/* This is not a normal case so we just grow the page file */
		if (d) {
			hashline->d = d;
			hashline->size = size;
		} else {
			if (prev == 0)
				hashtable[hash_val] = hashline->next;
			else
				prev->next = hashline->next;
			free(hashline);
			return 0;
		}
		return hashline->word;
	}
	if (d == 0)
		return 0;

	/* Add record */
	hashline = xmalloc(sizeof(struct hashentry) + strlen(word));
	hashline->next = hashtable[hash_val];
	hashline->d = d;
	hashline->size = size;
	strcpy(hashline->word, word);
	hashtable[hash_val] = hashline;
	return hashline->word;
}

static int hashvalue(char *word)
{
	register unsigned val = 0;
	register char *p = word;

	while (*p) {
		val = ((val << 4) ^ ((val >> 12) & 0xF) ^ ((*p++) & 0xFF));
	}
	val &= HASHSIZE - 1;
	return val;
}

/* All of it stays in memory, which is enough for that here. The original has a
   file for what is not in use when memory is short. */
unsigned memory_short(void)
{
	return 0;
}

void hash_init(void)
{
}
