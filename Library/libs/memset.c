#include <string.h>

void *memset(void *dest, int data, size_t len)
{
	char *p = dest;
	char v = (char)data;

#ifdef __arm__
	if (len >= 16) {
		uint32_t w = (uint8_t)data * 0x01010101UL;
		while ((uint32_t)p & 3) {
			*p++ = v;
			len--;
		}
		while (len >= 4) {
			*(uint32_t *)p = w;
			p += 4;
			len -= 4;
		}
	}
#endif
	while(len--)
		*p++ = v;
	return dest;
}
