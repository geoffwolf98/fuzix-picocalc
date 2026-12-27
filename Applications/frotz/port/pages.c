/*
 * pages.c - the story of a Z-machine without all of it in memory
 *
 * This file is part of the PicoCalc version of Frotz, and as Frotz is free software:
 * GNU General Public License, version 2 or (at your option) any later version.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "frotz.h"

#define PAGE (1L << PAGE_BITS)
#define NONE 0xFF

zbyte *pc_first, *pc_end;
long pc_base;
long low_end = LOW_SIZE;		/* from here on in pages */

extern int story_fd;			/* open once more, so that nobody moves it */
extern long story_start;		/* where the story starts in the file */

static zbyte *room;			/* PAGES pages */
static zbyte *where;			/* for each page of the story: the one in memory */
static zword what[PAGES];		/* the other way round */
static zbyte used[PAGES];
static int hand, code_page;

void pages_open(FILE *story)
{
	int n = (story_size + PAGE - 1) >> PAGE_BITS;

	pages_close();
#ifdef TEST_PAGES
	/* For the tests: as much as possible in pages. Only code and text come here */
	low_end = (z_header.dynamic_size + PAGE - 1) & -PAGE;
#endif
	code_page = NONE;
	if (story_size <= low_end)
		return;
	room = malloc(PAGES * PAGE);
	where = malloc(n);
	if (!room || !where)
		os_fatal("Out of memory");
	memset(where, NONE, n);
	memset(what, 0xFF, sizeof(what));
}

void pages_close(void)
{
	free(room);
	free(where);
	room = where = NULL;
}

/* The page of the story in memory. The one with the running code always stays */
static int get_page(int n)
{
	int p = where[n], got, r;
	long len = PAGE;

	if (p != NONE) {
		used[p] = 1;
		return p;
	}
	for (;; used[hand] = 0) {
		hand = (hand + 1) % PAGES;
		if (hand != code_page && !used[hand])
			break;
	}
	p = hand;
	if (what[p] != 0xFFFF)
		where[what[p]] = NONE;
	what[p] = 0xFFFF;
	if (((long)n << PAGE_BITS) + len > story_size)
		len = story_size - ((long)n << PAGE_BITS);
	if (lseek(story_fd, story_start + ((long)n << PAGE_BITS), SEEK_SET) == -1)
		os_fatal("Story file read error");
	for (got = 0; got < len; got += r) {
		r = read(story_fd, room + p * PAGE + got, len - got);
		if (r <= 0)
			os_fatal("Story file read error");
	}
	memset(room + p * PAGE + len, 0, PAGE - len);
	what[p] = n;
	where[n] = p;
	used[p] = 1;
	return p;
}

void set_pc(long addr)
{
	unsigned long in = addr - pc_base;

	/* Most jumps are short */
	if (pc_first && in < (unsigned long)(pc_end - pc_first)) {
		pcp = pc_first + in;
		return;
	}
	if (addr < 0 || addr >= story_size)
		os_fatal("Jump out of the story");
	if (addr < low_end) {
		pc_first = zmp;
		pc_end = zmp + (story_size < low_end ? story_size : low_end);
		pc_base = 0;
		code_page = NONE;
	} else {
		int p = get_page(addr >> PAGE_BITS);

		code_page = p;
		pc_first = room + p * PAGE;
		pc_end = pc_first + PAGE;
		pc_base = addr & -PAGE;
		if (pc_base + PAGE > story_size)
			pc_end = pc_first + (story_size - pc_base);
	}
	pcp = pc_first + (addr - pc_base);
}

/* The code goes on over the end of a page */
void next_piece(void)
{
	set_pc(pc_base + (pcp - pc_first));
}

zbyte high_byte(long addr)
{
	if (addr < low_end)
		return addr < 0 ? 0 : zmp[addr];
	if (addr >= story_size)
		return 0;
	return room[get_page(addr >> PAGE_BITS) * PAGE + (addr & (PAGE - 1))];
}
