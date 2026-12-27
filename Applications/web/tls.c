/*
 * https for wget and curl, with BearSSL: TLS 1.2 only, and the certificate of the
 * server is always checked.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include "bearssl.h"
#include "tls.h"
#ifdef ON_PC
#include <sys/random.h>
#else
#include <sys/ioctl.h>
#include "../../Kernel/platform/platform-rpipico/pico_ioctl.h"
/* FUZIX gives a program 4 kB of stack, above everything else. This is the last of what
 * is below it, so the stack can grow into it. build.sh looks if it really is the last */
char web_more_stack[6144] __attribute__((common, aligned(8)));
#endif

#ifndef ROOTS
#define ROOTS "/etc/ssl/roots"		/* those of the browsers, from roots.py */
#define OWN_ROOTS "/etc/ssl/cert.pem"	/* those that the owner adds */
#endif

static br_ssl_client_context client;
static br_x509_minimal_context x509;
static br_sslio_context io;
static unsigned char iobuf[BR_SSL_BUFSIZE_MONO];
static int no_roots;

/* ---- whom to trust ---- */

static br_x509_trust_anchor root;
static unsigned char key[1100];

static uint32_t le32(const unsigned char *p)
{
	return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Number n of those with this name in the packed file. *left is how many more it needs */
static int packed_root(const unsigned char *name, size_t *n)
{
	static unsigned char b[36 * 14];
	uint32_t count, at = 0;
	int fd = open(ROOTS, O_RDONLY), i, r, l, ok = 0;

	if (fd == -1)
		return 0;
	if (read(fd, b, 12) != 12 || memcmp(b, "ROOTS 1\n", 8))
		goto out;
	no_roots = 0;
	count = le32(b + 8);
	while (count && !at) {
		r = count > 14 ? 14 : count;
		if (read(fd, b, r * 36) != r * 36)
			goto out;
		count -= r;
		for (i = 0; i < r; i++)
			if (!memcmp(b + i * 36, name, 32) && (*n)-- == 0) {
				at = le32(b + i * 36 + 32);
				break;
			}
	}
	if (!at || lseek(fd, at, SEEK_SET) == -1 || read(fd, b, 4) != 4)
		goto out;
	l = b[2] | b[3] << 8;
	i = b[0] == 1 ? b[1] : 0;
	if (l + i > (int)sizeof(key) || read(fd, key, l + i) != l + i)
		goto out;
	root.flags = BR_X509_TA_CA;
	if (b[0] == 1) {
		root.pkey.key_type = BR_KEYTYPE_RSA;
		root.pkey.key.rsa.n = key;
		root.pkey.key.rsa.nlen = l;
		root.pkey.key.rsa.e = key + l;
		root.pkey.key.rsa.elen = i;
	} else {
		root.pkey.key_type = BR_KEYTYPE_EC;
		root.pkey.key.ec.curve = b[1];
		root.pkey.key.ec.q = key;
		root.pkey.key.ec.qlen = l;
	}
	ok = 1;
out:
	close(fd);
	return ok;
}

static br_x509_decoder_context cert;
static br_sha256_context cert_name;

static void name_part(void *c, const void *p, size_t l)
{
	br_sha256_update(c, p, l);
}

static void cert_part(void *c, const void *p, size_t l)
{
	br_x509_decoder_push(c, p, l);
}

/* The same in a file of certificates as text */
static int own_root(const unsigned char *name, size_t *n)
{
	static br_pem_decoder_context pem;
	static char b[512];
	unsigned char h[32];
	int fd = open(OWN_ROOTS, O_RDONLY), l = 0, i = 0, inside = 0, ok = 0;
	const br_x509_pkey *pk;

	if (fd == -1)
		return 0;
	br_pem_decoder_init(&pem);
	while (!ok) {
		if (i == l) {
			l = read(fd, b, sizeof(b));
			i = 0;
			if (l <= 0)
				break;
		}
		i += br_pem_decoder_push(&pem, b + i, l - i);
		switch (br_pem_decoder_event(&pem)) {
		case BR_PEM_BEGIN_OBJ:
			inside = !strcmp(br_pem_decoder_name(&pem), "CERTIFICATE");
			br_sha256_init(&cert_name);
			br_x509_decoder_init(&cert, name_part, &cert_name);
			br_pem_decoder_setdest(&pem, inside ? cert_part : 0, &cert);
			break;
		case BR_PEM_END_OBJ:
			pk = inside ? br_x509_decoder_get_pkey(&cert) : 0;
			br_sha256_out(&cert_name, h);
			if (!pk)
				break;
			no_roots = 0;
			if (memcmp(h, name, 32) || (*n)-- != 0)
				break;
			/* Its numbers are in the decoder, which stays as it is till the next */
			root.pkey = *pk;
			root.flags = br_x509_decoder_isCA(&cert) ? BR_X509_TA_CA : 0;
			ok = 1;
			break;
		case BR_PEM_ERROR:
			br_pem_decoder_init(&pem);
			break;
		}
	}
	close(fd);
	return ok;
}

/* BearSSL asks for the trusted certificates with this name one by one */
const br_x509_trust_anchor *br_x509_find_root(const unsigned char *name, size_t n)
{
	if (packed_root(name, &n) || own_root(name, &n))
		return &root;
	return 0;
}

/* ---- the connection ---- */

/* Only good numbers, or none and there is no connection */
static int noise(unsigned char *p)
{
#ifdef ON_PC
	return getrandom(p, 32, 0) == 32;
#else
	struct noise n;
	br_sha256_context h;
	int fd = open("/dev/sys", O_RDONLY), i;

	if (fd == -1)
		return 0;
	br_sha256_init(&h);
	for (i = 0; i < 16; i++) {
		if (ioctl(fd, PICOIOC_NOISE, &n) < 0) {
			close(fd);
			return 0;
		}
		br_sha256_update(&h, &n, sizeof(n));
	}
	br_sha256_out(&h, p);
	close(fd);
	return 1;
#endif
}

static const uint16_t suites[] = {
	BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
	BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
	BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
	BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
	BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
	BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
};

#ifdef STACK_TEST		/* how much of the stack was never used */
void stack_mark(void) { memset(web_more_stack, 0xA5, sizeof(web_more_stack)); }
int stack_free(void) { int i = 0; while (i < sizeof(web_more_stack) && web_more_stack[i] == (char)0xA5) i++; return i; }
#endif

static const char *early;

int tls_open(const char *host)
{
	br_ssl_engine_context *e = &client.eng;
	unsigned char seed[32];
	time_t now;

	early = 0;
	no_roots = 1;
	time(&now);
	if (now < 1767225600) {		/* 2026 */
		early = "set the clock first (setdate), or no certificate can be checked";
		return -1;
	}
	br_ssl_client_zero(&client);
	br_ssl_engine_set_versions(e, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(e, suites, sizeof(suites) / sizeof(suites[0]));
	br_x509_minimal_init(&x509, &br_sha256_vtable, 0, 0);
	br_ssl_engine_set_rsavrfy(e, br_rsa_i31_pkcs1_vrfy);
	br_ssl_engine_set_ec(e, &br_ec_all_m31);
	br_ssl_engine_set_ecdsa(e, br_ecdsa_i31_vrfy_asn1);
	br_x509_minimal_set_rsa(&x509, br_rsa_i31_pkcs1_vrfy);
	br_x509_minimal_set_ecdsa(&x509, &br_ec_all_m31, br_ecdsa_i31_vrfy_asn1);
	br_ssl_engine_set_hash(e, br_sha256_ID, &br_sha256_vtable);
	br_ssl_engine_set_hash(e, br_sha384_ID, &br_sha384_vtable);
	br_ssl_engine_set_hash(e, br_sha512_ID, &br_sha512_vtable);
	br_x509_minimal_set_hash(&x509, br_sha256_ID, &br_sha256_vtable);
	br_x509_minimal_set_hash(&x509, br_sha384_ID, &br_sha384_vtable);
	br_x509_minimal_set_hash(&x509, br_sha512_ID, &br_sha512_vtable);
	br_x509_minimal_set_time(&x509, now / 86400 + 719528, now % 86400);
	br_ssl_engine_set_x509(e, &x509.vtable);
	br_ssl_engine_set_prf_sha256(e, &br_tls12_sha256_prf);
	br_ssl_engine_set_prf_sha384(e, &br_tls12_sha384_prf);
	br_ssl_engine_set_gcm(e, &br_sslrec_in_gcm_vtable, &br_sslrec_out_gcm_vtable);
	br_ssl_engine_set_aes_ctr(e, &br_aes_ct_ctr_vtable);
	br_ssl_engine_set_ghash(e, &br_ghash_ctmul32);
	br_ssl_engine_set_chapol(e, &br_sslrec_in_chapol_vtable, &br_sslrec_out_chapol_vtable);
	br_ssl_engine_set_chacha20(e, &br_chacha20_ct_run);
	br_ssl_engine_set_poly1305(e, &br_poly1305_ctmul32_run);
	br_ssl_engine_set_buffer(e, iobuf, sizeof(iobuf), 0);
	if (!noise(seed)) {
		early = "no random numbers";
		return -1;
	}
	br_ssl_engine_inject_entropy(e, seed, sizeof(seed));
	memset(seed, 0, sizeof(seed));
	if (!br_ssl_client_reset(&client, host, 0))
		return -1;
	br_sslio_init(&io, e, net_read, 0, net_write, 0);
	/* This does all of the greetings */
	return br_sslio_flush(&io);
}

int tls_read(void *p, size_t l)
{
	int n = br_sslio_read(&io, p, l);

	if (n >= 0)
		return n;
	/* The end only counts if the server said so: anybody can cut a line */
	return br_ssl_engine_last_error(&client.eng) == BR_ERR_OK ? 0 : -1;
}

int tls_write(const void *p, size_t l)
{
	return br_sslio_write_all(&io, p, l) ? -1 : (int)l;
}

int tls_flush(void)
{
	return br_sslio_flush(&io);
}

int tls_distrust(void)
{
	int e = br_ssl_engine_last_error(&client.eng);

	return !early && e >= 32 && e < 64;
}

const char *tls_error(void)
{
	static char other[40];
	int e = br_ssl_engine_last_error(&client.eng);

	if (early)
		return early;
	switch (e) {
	case BR_ERR_OK:
	case BR_ERR_IO:
		return 0;
	case BR_ERR_X509_NOT_TRUSTED:
		return no_roots ? "there are no certificates in /etc/ssl/roots" :
			"nobody we trust vouches for this server";
	case BR_ERR_X509_EXPIRED:
		return "its certificate is out of date, or our clock is wrong";
	case BR_ERR_X509_BAD_SERVER_NAME:
		return "its certificate is for another server";
	case BR_ERR_X509_BAD_SIGNATURE:
		return "its certificate is forged or damaged";
	case BR_ERR_UNSUPPORTED_VERSION:
	case BR_ERR_BAD_CIPHER_SUITE:
	case BR_ERR_RECV_FATAL_ALERT + 40:
	case BR_ERR_RECV_FATAL_ALERT + 70:
		return "we have no encryption in common, only TLS 1.2 works here";
	case BR_ERR_BAD_VERSION:
	case BR_ERR_UNEXPECTED:
		return "this is no https server";
	}
	if (e >= 32 && e < 64)
		sprintf(other, "bad certificate, error %d", e);
	else
		sprintf(other, "encryption error %d", e);
	return other;
}
