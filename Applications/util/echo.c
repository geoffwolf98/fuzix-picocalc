/* echo command */

#include <stdio.h>
#include <string.h>
#include <ctype.h>

int main(int argc, const char *argv[])
{
    register const char *p;
    char c;
    int  i, nflag, eflag;

    nflag = eflag = 0;
    p = *(++argv);

    /* -n, -e, -E, or some of them in one word. Any other word is text, all of it */
    while (p && *p == '-' && p[1] && p[1 + strspn(p + 1, "neE")] == 0) {
	while ((c = *++p) != 0) {
	    if (c == 'n')
		nflag = 1;
	    else
		eflag = c == 'e';
	}
	p = *(++argv);
    }
    
    while ((p = *argv++) != NULL) {
	while ((c = *p++) != '\0') {
	    if (c == '\\' && eflag) {
	        switch (*p++) {
	        case '0':  c = 0;
	        	   for (i = 0; i < 3 && *p >= '0' && *p <= '7'; ++i)
	        	       c = (c << 3) + *p++ - '0';
	        	   break;
		case 'x':  if (!isxdigit((unsigned char)*p)) {
			       --p;
			       break;
			   }
			   c = 0;
			   for (i = 0; i < 2 && isxdigit((unsigned char)*p); ++i, ++p)
			       c = (c << 4) + (*p <= '9' ? *p - '0' : (*p & 15) + 9);
			   break;
		case 'a':  c = '\a'; break;
		case 'e':  c = '\033'; break;
		case 'b':  c = '\b'; break;
		case 'c':  return 0;
		case 'f':  c = '\f'; break;
		case 'n':  c = '\n'; break;
		case 'r':  c = '\r'; break;
		case 't':  c = '\t'; break;
		case 'v':  c = '\v'; break;
		case '\\': break;
		default:   --p; break;
		}
	    }
	    putchar(c);
	}
	if (*argv) putchar(' ');
    }
    if (!nflag) putchar('\n');
    
    return 0;
}
