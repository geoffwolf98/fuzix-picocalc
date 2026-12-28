/* UNIX V7 source code: see /COPYRIGHT or www.tuhs.org for details. */
/* Changes: Copyright (c) 1999 Robert Nordier. All rights reserved. */

#
/*
 *	UNIX shell
 *
 *	S. R. Bourne
 *	Bell Telephone Laboratories
 *
 */

#include	"defs.h"
#include 	<dirent.h>
#include	<string.h>
#include	<sys/types.h>
#define DIRSIZ 31
#include	<sys/stat.h>

/* We can't detect Fuzix yet --- this will do for now. */
#if !defined(__gnu_linux__)
#define FUZIX_INTERNAL_DIR_API
#endif

/* globals (file name generation)
 *
 * "*" in params matches r.e ".*"
 * "?" in params matches r.e. "."
 * "[...]" in params matches character class
 * "[...a-z...]" in params matches a through z.
 *
 */

static void addg(const char *as1, char *as2, const char *as3);


int expand(char *as, int rflg)
{
	int count;
	BOOL dir = 0;
	STRING rescan = 0;
	register char *s, *cs, *fs;
	ARGPTR schain = gchain;
	STATBUF statb;
#ifdef FUZIX_INTERNAL_DIR_API
	/* Use the internal API to avoid sucking in readdir and thus malloc */
	struct __dirent entry;
	char name[DIRSIZ];	/* a full one has no 0 behind it there */
	int dirf;
#else
	struct dirent* entry;
	DIR* dirf;
#endif

	if (trapnote & SIGSET)
		return (0);

	s = cs = as;

	/* "/usr/"* is not another place than /usr/ */
	while (*s) {
		if (*s == HIGH)
			s++;
		else if (*s == (char) ('/' | QUOTE))
			*s = '/';
		s++;
	}
	s = as;

	/* check for meta chars */
	{
		register BOOL slash;
		slash = 0;
		while (!fngchar(*cs)) {
			if (*cs++ == 0) {
				if (rflg && slash) {
					break;
				} else {
					return (0);
				}
			} else if (*cs == '/') {
				slash++;
			}
		}
	}

	for (;;) {
		if (cs == s) {
			s = (char *)nullstr;
			break;
		} else if (*--cs == '/') {
			*cs = 0;
			if (s == cs) {
				s = "/";
			}
			break;
		}
	}

	#ifdef FUZIX_INTERNAL_DIR_API
		fs = s;
	#else
		fs = (s == nullstr) ? "." : s;
	#endif

	/* Without the quotes. It is gone when the stack is used again */
	{
		register char *t = locstak();
		needstak(t, length(fs));
		t = locstak();
		movstr(fs, t);
		trim(t);
		fs = t;
	}

	if (stat(fs, &statb) >= 0
	    && (statb.st_mode & S_IFMT) == S_IFDIR)
	{
		#ifdef FUZIX_INTERNAL_DIR_API
			if ((dirf = open(fs, 0)) > 0)
		#else
			if (dirf = opendir(fs))
		#endif
			{
				dir++;
			}
	}
	count = 0;
	if (*cs == 0) {
		*cs++ = 0200;
	}
	if (dir) {		/* check for rescan */
		register char *rs;
		rs = cs;

		do {
			if (*rs == '/') {
				rescan = rs;
				*rs = 0;
				gchain = 0;
			}
		} while (*rs++);

		/* We don't want to use opendir as it uses calloc and sucks in malloc so we get
		   down and dirty */
		#ifdef FUZIX_INTERNAL_DIR_API
			while (_getdirent(dirf, (void *) &entry, 32) == 32 && (trapnote & SIGSET) == 0) {
				if (entry.d_ino == 0 || (*entry.d_name == '.' && *cs != '.'))
					continue;
				memcpy(name, entry.d_name, DIRSIZ - 1);
				name[DIRSIZ - 1] = 0;
				if (gmatch(name, cs)) {
					addg(s, name, rescan);
					count++;
				}
			}
			close(dirf);
		#else
			while ((entry = readdir(dirf)) && (trapnote & SIGSET) == 0) {
				if (entry->d_ino == 0 || (*entry->d_name == '.' && *cs != '.'))
					continue;
				if (gmatch(entry->d_name, cs)) {
					addg(s, entry->d_name, rescan);
					count++;
				}
			}
			closedir(dirf);
		#endif

		if (rescan) {
			register ARGPTR rchain;
			rchain = gchain;
			gchain = schain;
			if (count) {
				count = 0;
				while (rchain) {
					count += expand(rchain->argval, 1);
					rchain = rchain->argnxt;
				}
			}
			*rescan = '/';
		}
	}

	{
		register char c;
		s = as;
		while ( (c = *s) ) {
			if (c == HIGH && s[1])
				s += 2;
			else
				*s++ = (c & STRIP ? c : '/');
		}
	}
	return count;
}

int gmatch(register char *s, register char *p)
{
	register int scc;
	char c;

	/* s is as it is, p has the quotes */
	scc = *s++ & 0377;
	switch (c = *p++) {
	case HIGH:
		return (*p && scc == (*p & 0377)) ? gmatch(s, p + 1) : 0;


	case '[':
		{
			BOOL ok;
			int lc;
			BOOL not = 0;
			ok = 0;
			lc = 077777;
			if (*p == '!') {
				not = 1;
				p++;
			}
			while ( (c = *p++) ) {
				if (c == ']') {
					return (scc && !ok == not ? gmatch(s, p) : 0);
				} else if (c == MINUS && lc != 077777 && *p != ']') {
					if (*p == HIGH)
						c = *++p;
					else
						c = *p & STRIP;
					if (*p == 0)
						return (0);
					p++;
					if (lc <= scc && scc <= (c & 0377)) {
						ok++;
					}
				} else {
					if (c == HIGH && *p)
						lc = *p++ & 0377;
					else
						lc = c & STRIP;
					if (scc == lc) {
						ok++;
					}
				}
			}
			return (0);
		}

	default:
		if ((c & STRIP) != scc)
			return (0);

	case '?':
		return (scc ? gmatch(s, p) : 0);

	case '*':
		if (*p == 0)
			return 1;
		--s;
		do {
			if (gmatch(s, p))
				return 1;
		} while (*s++);
		return 0;

	case 0:
		return (scc == 0);
	}
}

static void addg(const char *as1, char *as2, const char *as3)
{
	register const char *s1;
	register char *s2;
	register int c;

	s2 = locstak() + BYTESPERWORD;
	needstak(s2, length(as1) + 2 * length(as2) + (as3 ? length(as3) : 0));

	s1 = as1;
	while ( (c = *s1++) ) {
		if (c == 0200) {
			*s2++ = '/';
			break;
		}
		*s2++ = c;
		if ((char) c == HIGH && *s1)
			*s2++ = *s1++;
	}
	/* A name can have a * itself */
	s1 = as2;
	while ( (c = *s1++) ) {
		if (c & QUOTE)
			*s2++ = HIGH;
		*s2++ = c | QUOTE;
	}
	*s2 = 0;
	if ( (s1 = as3) ) {
		*s2++ = '/';
		while ( (*s2++ = *++s1) );
	}
	makearg(endstak(s2));
}

void makearg(register char *args)
{
	((ARGPTR) args)->argnxt = gchain;
	gchain = (ARGPTR) args;
}
