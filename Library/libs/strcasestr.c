/* Another BSDism */

#include <string.h>
#include <ctype.h>

char *strcasestr(const char *haystack, const char *needle)
{
  size_t s = strlen(needle);
  char c = tolower(needle[0]);

  if (!s)
    return (char *)haystack;
  while(*haystack) {
    /* check the lead byte here for speed */
    if (tolower(*haystack) == c) {
      if (strncasecmp(needle, haystack, s) == 0)
        return (char *)haystack;
    }
    haystack++;
  }
  return NULL;
}
