/* https for fetch.c. The socket is read and written with these two of its own */
extern int net_read(void *none, unsigned char *p, size_t l);
extern int net_write(void *none, const unsigned char *p, size_t l);

extern int tls_open(const char *host);		/* 0 if all is well */
extern int tls_read(void *p, size_t l);		/* as read() */
extern int tls_write(const void *p, size_t l);
extern int tls_flush(void);
extern const char *tls_error(void);		/* what went wrong, NULL if nothing did */
extern int tls_distrust(void);			/* it was the certificate */
