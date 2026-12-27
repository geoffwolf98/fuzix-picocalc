/*
 * pages.h - the story of a Z-machine without all of it in memory
 *
 * This file is part of the PicoCalc version of Frotz, and as Frotz is free software:
 * GNU General Public License, version 2 or (at your option) any later version.
 *
 * A story can be larger than a FUZIX program. The first 64 KB are in memory: that is
 * all a game can reach with an address, and more than all that it can change. From
 * there on are only code and text, and those are read from the file when needed.
 */
#ifndef PAGES_H
#define PAGES_H

#define LOW_SIZE 0x10000L		/* in memory, and two bytes more for a word at the end */
#ifndef PAGE_BITS
#define PAGE_BITS 10
#endif
#ifndef PAGES
#define PAGES 64			/* pages of 1 KB in memory */
#endif

extern zbyte *pcp;			/* the next byte of code */
extern zbyte *pc_first, *pc_end;	/* the piece it is in, */
extern long pc_base;			/* and the address of that */

void pages_open(FILE *story);
void pages_close(void);
void set_pc(long addr);
void next_piece(void);
zbyte high_byte(long addr);

#endif
