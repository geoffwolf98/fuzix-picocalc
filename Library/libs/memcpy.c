#include <string.h>

void *memcpy(void *dest, const void *src, size_t len)
{
	uint8_t *dp = dest;
	const uint8_t *sp = src;
#ifdef __arm__
	/* Words, if both can start at one together */
	if (len >= 16 && !(((uint32_t)dp ^ (uint32_t)sp) & 3)) {
		while ((uint32_t)dp & 3) {
			*dp++ = *sp++;
			len--;
		}
		while (len >= 16) {
			uint32_t *dw = (uint32_t *)dp;
			const uint32_t *sw = (const uint32_t *)sp;
			uint32_t a = sw[0], b = sw[1], c = sw[2], d = sw[3];
			dw[0] = a;
			dw[1] = b;
			dw[2] = c;
			dw[3] = d;
			dp += 16;
			sp += 16;
			len -= 16;
		}
	}
#endif
	while(len-- > 0)
		*dp++=*sp++;
	return dest;
}
