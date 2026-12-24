/* file: say what kind of file something is */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/stat.h>

static unsigned char b[1024];

static const struct {
	uint16_t off;
	uint8_t len;
	const char *magic;
	const char *what;
} tab[] = {
	{ 0, 4, "\177ELF", NULL },
	{ 0, 2, "\250\200", "FUZIX executable (8/16 bit)" },
	{ 0, 2, "#!", "script" },
	{ 0, 2, "\037\213", "gzip compressed data" },
	{ 0, 2, "\037\235", "compress'd data" },
	{ 0, 3, "BZh", "bzip2 compressed data" },
	{ 0, 4, "PK\003\004", "Zip archive" },
	{ 0, 8, "!<arch>\n", "ar archive or library" },
	{ 257, 5, "ustar", "tar archive" },
	{ 0, 4, "UF2\n", "UF2 firmware image" },
	{ 0, 8, "\211PNG\r\n\032\n", "PNG image" },
	{ 0, 3, "GIF", "GIF image" },
	{ 0, 3, "\377\330\377", "JPEG image" },
	{ 0, 5, "%PDF-", "PDF document" },
	{ 0, 3, "ID3", "MP3 audio" },
	{ 0, 4, "RIFF", "RIFF data (WAV or AVI)" },
	{ 0, 4, "NES\032", "NES cartridge" },
	{ 512, 2, "\306\061", "FUZIX filesystem" },
	{ 510, 2, "\125\252", "boot sector or partition table" },
	{ 0, 2, "BM", "BMP image" },
};

static int has(int n, const char *s)
{
	int l = strlen(s), i;

	for (i = 0; i + l <= n; i++)
		if (memcmp(b + i, s, l) == 0)
			return 1;
	return 0;
}

static const char *text(int n)
{
	int i, high = 0;

	for (i = 0; i < n; i++) {
		unsigned char c = b[i];
		if (c >= 128)
			high = 1;
		else if (c == 127 || (c < 32 && (c < 7 || c > 13) && c != 27))
			return "data";
	}
	if (high)
		return "text, not plain ASCII";
	if (b[0] == '.' && b[1] >= 'A' && b[1] <= 'Z' && has(n, "\n.SH"))
		return "manual page";
	if (has(n, "#include") || has(n, "#define"))
		return "C source";
	return "ASCII text";
}

static const char *content(int fd)
{
	int n = read(fd, b, sizeof(b));
	unsigned i;

	if (n < 0)
		return "cannot read";
	if (n == 0)
		return "empty";
	for (i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
		if (tab[i].off + tab[i].len <= n &&
		    memcmp(b + tab[i].off, tab[i].magic, tab[i].len) == 0) {
			if (tab[i].what)
				return tab[i].what;
			/* e_machine */
			if (n > 19 && b[4] == 1 && b[18] == 40 && b[19] == 0)
				return "ELF 32-bit ARM executable";
			return "ELF file for another machine";
		}
	return text(n);
}

int main(int argc, char *argv[])
{
	struct stat st;
	int i, fd, bad = 0;

	if (argc < 2) {
		fputs("usage: file name...\n", stderr);
		return 2;
	}
	for (i = 1; i < argc; i++) {
		const char *what;

		printf("%s: ", argv[i]);
		if (stat(argv[i], &st)) {
			puts("cannot open");
			bad = 1;
			continue;
		}
		if (S_ISDIR(st.st_mode))
			what = "directory";
		else if (S_ISCHR(st.st_mode) || S_ISBLK(st.st_mode)) {
			printf("%s device %d/%d\n",
			       S_ISCHR(st.st_mode) ? "character" : "block",
			       (int)major(st.st_rdev), (int)minor(st.st_rdev));
			continue;
		} else if (S_ISFIFO(st.st_mode))
			what = "named pipe";
		else if ((fd = open(argv[i], O_RDONLY)) == -1)
			what = "cannot open";
		else {
			what = content(fd);
			close(fd);
		}
		puts(what);
	}
	return bad;
}
