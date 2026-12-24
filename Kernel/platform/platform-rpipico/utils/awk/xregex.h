/* Extended regular expressions for awk, see regex.c */
#ifndef XREGEX_H
#define XREGEX_H

typedef struct {
	int rm_so, rm_eo;
} regmatch_t;

typedef struct {
	struct inst *prog;
	unsigned char (*set)[32];
	unsigned short *work;		/* two lists, and a mark for each */
	unsigned short len, sets, gen;
	unsigned char icase, any, first[32];
} regex_t;

#define REG_EXTENDED	1		/* always */
#define REG_ICASE	2
#define REG_NOTBOL	1
#define REG_NOMATCH	1

#define regcomp awk_regcomp
#define regexec awk_regexec
#define regfree awk_regfree
int regcomp(regex_t *re, const char *s, int flags);
int regexec(const regex_t *re, const char *s, int n, regmatch_t *m, int flags);
void regfree(regex_t *re);

#endif
