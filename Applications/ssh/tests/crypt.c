/* RFC 7748 6.1, RFC 8032 7.1 test 2, FIPS 180 and RFC 8439 2.5.2, 2.4.2 */
#include "includes.h"
#include "curve25519.h"
#include "tomcrypt.h"
#include <stdio.h>
static int bad;
static void hex(const char *h, unsigned char *b) { while (*h) { int i, v = 0; for (i = 0; i < 2; i++, h++) v = v * 16 + (*h <= '9' ? *h - '0' : *h - 'a' + 10); *b++ = v; } }
static void is(const char *what, const unsigned char *g, const char *h) { unsigned char w[128]; hex(h, w); if (memcmp(g, w, strlen(h) / 2)) { bad++; printf("FAIL %s\n", what); } else printf("ok %s\n", what); }
void genrandom(unsigned char *b, unsigned int n) { memset(b, 7, n); }
void dropbear_exit(const char *f, ...) { printf("exit %s\n", f); _exit(1); }
int main(void) {
	unsigned char a[64], b[64], q[64], s[64], pk[32], m[4]; unsigned long n = 64; hash_state h; poly1305_state p; chacha_state c; static const unsigned char nine[32] = { 9 };
	hex("729efd38feb35fe89fd9a03d1a982a7209e53d11fa3241e060fae99fc7df9fc7", a);
	dropbear_curve25519_scalarmult(q, a, nine); is("x25519 public", q, "6fcf89e76ce58d17859c09b5d6f57338cfd29b387b1e259b316e988a21dd0b03");
	hex("0ed74649b1c28831842cef65a4624d2b5bbb967e672f165bce5bef6586e8f831", b);
	dropbear_curve25519_scalarmult(q, a, b); is("x25519 shared", q, "4b35d6d80cd82a2dc5507a11a4d56781a900c1da9b83b85e4f8f376a04a4ab5d");
	hex("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", a); hex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", pk); m[0] = 0x72;
	dropbear_ed25519_sign(m, 1, s, &n, a, pk); is("ed25519 sign", s, "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
	if (dropbear_ed25519_verify(m, 1, s, n, pk)) bad++, puts("FAIL verify"); s[3] ^= 1; if (!dropbear_ed25519_verify(m, 1, s, n, pk)) bad++, puts("FAIL verify of a bad one");
	sha256_init(&h); sha256_process(&h, (void *)"abc", 3); sha256_done(&h, q); is("sha256", q, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	sha512_init(&h); sha512_process(&h, (void *)"abc", 3); sha512_done(&h, q); is("sha512", q, "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
	hex("85d6be7857556d337f4452fe42d506a80103808afb0db2fd4abff6af4149f51b", a); poly1305_init(&p, a, 32); poly1305_process(&p, (void *)"Cryptographic Forum Research Group", 34); n = 16; poly1305_done(&p, q, &n); is("poly1305", q, "a8061dc1305136c6c22b8baf0c0127a9");
	{ int i; for (i = 0; i < 32; i++) a[i] = i; hex("000000090000004a00000000", b); chacha_setup(&c, a, 32, 20); chacha_ivctr32(&c, b, 12, 1); memset(b, 0, 64); chacha_crypt(&c, b, 64, q); is("chacha20", q, "10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4e"); }
	{ extern char ssh_more_stack[]; int i; for (i = 0; i < 12288 && !ssh_more_stack[i]; i++); printf("stack used: %d\n", 12288 - i + 4096); }
	printf("%d bad\n", bad); return bad; }
