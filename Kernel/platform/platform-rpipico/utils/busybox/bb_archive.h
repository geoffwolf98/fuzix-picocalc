/* From BusyBox 1.36.1, GPLv2 or later. Changed for FUZIX: only what gzip needs */
typedef struct transformer_state_t {
	smallint signature_skipped;
	int src_fd, dst_fd;
	off_t bytes_out, bytes_in;
	uint32_t crc32;
	time_t mtime;
} transformer_state_t;

#define init_transformer_state(x) memset(x, 0, sizeof(*(x)))
#define GZIP_MAGIC 0x8b1f
#define COMPRESS_MAGIC 0x9d1f
ssize_t transformer_write(transformer_state_t *x, const void *p, size_t n);
int check_signature16(transformer_state_t *x, unsigned magic);
long long unpack_gz_stream(transformer_state_t *x);
char *append_ext(char *name, const char *ext);
int bbunpack(char **argv, long long (*unpacker)(transformer_state_t *),
	char *(*make_new_name)(char *name, const char *ext), const char *ext);
int gunzip_main(int argc, char **argv);
#define BBUNPK_OPTSTR "cfkvq"
#define BBUNPK_OPTSTRLEN 5
#define BBUNPK_OPTSTRMASK ((1 << BBUNPK_OPTSTRLEN) - 1)
enum {
	BBUNPK_OPT_STDOUT = 1, BBUNPK_OPT_FORCE = 2, BBUNPK_OPT_KEEP = 4, BBUNPK_OPT_VERBOSE = 8,
	BBUNPK_OPT_QUIET = 16, BBUNPK_OPT_DECOMPRESS = 32, BBUNPK_OPT_TEST = 64,
	BBUNPK_SEAMLESS_MAGIC = 0
};
