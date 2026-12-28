#include <string.h>

size_t strlcpy(char *dst, const char *src, size_t dstsize)
{
  size_t len = strlen(src);
  size_t cp = len >= dstsize ? dstsize - 1 : len;
  if (dstsize == 0)
    return len;
  memcpy(dst, src, cp);
  dst[cp] = 0;
  return len;
}

size_t strlcat(char *dst, const char *src, size_t dstsize)
{
  size_t len = strnlen(dst, dstsize);
  /* No room at all: existing string fills the buffer */
  if (len >= dstsize)
    return len + strlen(src);
  return len + strlcpy(dst + len, src, dstsize - len);
}

  