/* md5sum and sha256sum: a checksum that also shows a change made on purpose
   (for md5, only against accidents). The name says which. From RFC 1321 and FIPS 180-4. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

static const uint32_t K5[64] = {
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
	0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
	0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
	0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
	0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
	0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
	0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};
static const uint8_t R5[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };

static const uint32_t K2[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static uint32_t h[8];
static uint8_t sha;
static uint8_t buf[8192];

#define ROL(x, n) ((x) << (n) | (x) >> (32 - (n)))
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))

static void md5_block(const uint8_t *p)
{
	uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3], f;
	int i, g;

	for (i = 0; i < 16; i++, p += 4)
		w[i] = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
	for (i = 0; i < 64; i++) {
		if (i < 16) { f = (b & c) | (~b & d); g = i; }
		else if (i < 32) { f = (d & b) | (~d & c); g = 5 * i + 1; }
		else if (i < 48) { f = b ^ c ^ d; g = 3 * i + 5; }
		else { f = c ^ (b | ~d); g = 7 * i; }
		f += a + K5[i] + w[g & 15];
		g = R5[i >> 4][i & 3];
		a = d; d = c; c = b;
		b += ROL(f, g);
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}

static void sha_block(const uint8_t *p)
{
	static uint32_t w[64];
	uint32_t s[8], a, b;
	int i;

	for (i = 0; i < 16; i++, p += 4)
		w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
	for (; i < 64; i++)
		w[i] = w[i - 16] + w[i - 7] +
			(ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) +
			(ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
	memcpy(s, h, sizeof(s));
	for (i = 0; i < 64; i++) {
		a = s[7] + (ROR(s[4], 6) ^ ROR(s[4], 11) ^ ROR(s[4], 25)) +
			((s[4] & s[5]) ^ (~s[4] & s[6])) + K2[i] + w[i];
		b = (ROR(s[0], 2) ^ ROR(s[0], 13) ^ ROR(s[0], 22)) +
			((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + a;
		s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = a + b;
	}
	for (i = 0; i < 8; i++)
		h[i] += s[i];
}

static void blocks(const uint8_t *p, unsigned n)
{
	for (; n >= 64; n -= 64, p += 64)
		if (sha)
			sha_block(p);
		else
			md5_block(p);
}

/* The checksum of a file as text, or 0 when it can not be read */
static int sum(const char *name, char *text)
{
	static const uint32_t begin5[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	static const uint32_t begin2[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
		0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	uint32_t low = 0, high = 0;
	unsigned have = 0, i;
	int fd = 0, n;

	if (strcmp(name, "-") && (fd = open(name, O_RDONLY)) == -1)
		return 0;
	memcpy(h, sha ? begin2 : begin5, sha ? sizeof(begin2) : sizeof(begin5));
	/* A pipe gives what it has: only whole blocks go on */
	while ((n = read(fd, buf + have, sizeof(buf) - 72 - have)) > 0) {
		low += n;
		if (low < (uint32_t)n)
			high++;
		have += n;
		blocks(buf, have);
		memmove(buf, buf + (have & ~63), have & 63);
		have &= 63;
	}
	i = errno;
	if (fd)
		close(fd);
	if (n < 0) {
		errno = i;
		return 0;
	}
	high = high << 3 | low >> 29;
	low <<= 3;
	buf[have++] = 0x80;
	while ((have & 63) != 56)
		buf[have++] = 0;
	for (i = 0; i < 8; i++) {
		n = sha ? 7 - i : i;
		buf[have++] = (n < 4 ? low : high) >> (n & 3) * 8;
	}
	blocks(buf, have);
	for (i = 0; i < (sha ? 32 : 16); i++)
		sprintf(text + 2 * i, "%02x", (unsigned)(h[i >> 2] >> (sha ? 3 - (i & 3) : i & 3) * 8 & 255));
	return 1;
}

static int check(const char *me, const char *list)
{
	static char line[600];
	char is[65];
	FILE *f = strcmp(list, "-") ? fopen(list, "r") : stdin;
	char *p;
	unsigned digits = sha ? 64 : 32, bad = 0, seen = 0;

	if (!f) {
		fprintf(stderr, "%s: %s: %s\n", me, list, strerror(errno));
		return 1;
	}
	while (fgets(line, sizeof(line), f)) {
		p = line + strlen(line);
		while (p > line && (p[-1] == '\n' || p[-1] == '\r'))
			*--p = 0;
		for (p = line; *p; p++)
			if (*p >= 'A' && *p <= 'F' && p < line + digits)
				*p += 'a' - 'A';
		/* The sum, a space, a space or a star, and the name */
		if (strspn(line, "0123456789abcdef") != digits || line[digits] != ' ' ||
			(line[digits + 1] != ' ' && line[digits + 1] != '*') || !line[digits + 2])
			continue;
		line[digits] = 0;
		p = line + digits + 2;
		seen++;
		if (!sum(p, is)) {
			printf("%s: %s\n", p, strerror(errno));
			bad++;
		} else if (strcmp(is, line)) {
			printf("%s: FAILED\n", p);
			bad++;
		} else
			printf("%s: OK\n", p);
		fflush(stdout);
	}
	if (f != stdin)
		fclose(f);
	if (!seen)
		fprintf(stderr, "%s: %s: no checksums of this kind in it\n", me, list);
	return bad || !seen;
}

int main(int argc, char *argv[])
{
	const char *me = strrchr(argv[0], '/');
	char is[65];
	int c, bad = 0, list = 0;

	me = me ? me + 1 : argv[0];
	sha = strncmp(me, "sha", 3) == 0;
	while ((c = getopt(argc, argv, "bct")) != -1)
		switch (c) {
		case 'b':
		case 't': break;
		case 'c': list = 1; break;
		default:
			fprintf(stderr, "usage: %s [-c] [file ...]\n", me);
			return 1;
		}
	if (optind == argc)
		argv[--optind] = "-";
	for (; optind < argc; optind++) {
		if (list) {
			bad |= check(me, argv[optind]);
			continue;
		}
		if (sum(argv[optind], is))
			printf("%s  %s\n", is, argv[optind]);
		else {
			fprintf(stderr, "%s: %s: %s\n", me, argv[optind], strerror(errno));
			bad = 1;
		}
		fflush(stdout);
	}
	return bad;
}
