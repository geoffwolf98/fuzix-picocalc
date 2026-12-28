#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

typedef uintptr_t uaddr_t, uptr_t;
#define BLKSIZE 512
#define BLKSHIFT 9
#define E2BIG 7
#define ALIGNUP(v) (((v) + 3) & ~3)
#define min(a, b) ((a) < (b) ? (a) : (b))
static struct { int u_error; } udata;
static int held;
static void *tmpbuf(void) { held++; void *p = malloc(BLKSIZE); memset(p, 0xEE, BLKSIZE); return p; }
static void tmpfree(void *p) { held--; free(p); }
static uint8_t ugetc(const void *p) { return *(const uint8_t *)p; }
static uptr_t ugetp(void *p) { return *(uptr_t *)p; }
static void uputp(uptr_t v, void *p) { *(uptr_t *)p = v; }
static void uput(const void *a, void *b, size_t n) { memcpy(b, a, n); }
#include "args.h"

int main(void)
{
	static char *in[5000]; static char text[9000];
	int round, bad = 0, refused = 0, most = 0;

	for (round = 0; round < 20000; round++) {
		struct arg_bufs a = { 0 };
		int argc = 0, len = 0, want = rand() % 4400, i, got; char *p = text;
		int longest = (int[]){ 1, 3, 40, 600, 4100 }[rand() % 5];

		while (len < want && argc < 4999) {
			int n = rand() % longest;
			in[argc++] = p; for (i = 0; i < n; i++) *p++ = 1 + rand() % 255; *p++ = 0;
			len = p - text; if (len > 4500) break;
		}
		if (round % 50 == 0) { argc = 1; in[0] = text; len = 4094 + round / 50 % 5; memset(text, 'x', len - 1); text[len - 1] = 0; }
		in[argc] = NULL; udata.u_error = 0;
		if (args_read((uint8_t **)in, &a)) { refused++; if (len <= 4096 || udata.u_error != E2BIG) { bad++; printf("refused %d\n", len); } }
		else {
			/* As much stack as the loader gives, and not a byte more */
			size_t size = 4096 + args_extra(&a); uint8_t *stack = malloc(size), **v;
			memset(stack, 0, size);
			if (len > 4096) bad++, printf("took %d\n", len);
			v = args_write(stack + size - 4, &a, &got);
			if (got != argc || v[argc]) bad++, printf("%d arguments, not %d\n", got, argc);
			else for (i = 0; i < argc; i++) if (strcmp((char *)v[i], in[i])) { bad++; printf("argument %d of %d is another\n", i, argc); break; }
			if ((uint8_t *)v - stack < 2500) bad++, printf("only %d bytes of stack left with %d\n", (int)((uint8_t *)v - stack), len);
			if (((uintptr_t)v & 3)) bad++, printf("not on 4\n");
			if (len > most) most = len;
			free(stack);
		}
		args_free(&a);
		if (held) { printf("%d buffers not given back\n", held); return 1; }
	}
	printf("%d lists of arguments, up to %d characters, %d refused: %d bad\n", round, most, refused, bad);
	return bad != 0;
}
