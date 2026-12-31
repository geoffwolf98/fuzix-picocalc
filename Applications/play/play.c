/*
 *	play: music from files, on the speaker of the PicoCalc or its headphones.
 *
 *	MP3 with libmad, see mad/, and WAV. The samples go to /dev/audio, which has room
 *	for less than 0.2 seconds: that writing waits is what keeps the time. Once a
 *	piece of music is written the keys are looked at.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include "bit.h"
#include "fixed.h"
#include "stream.h"
#include "frame.h"
#include "synth.h"
#include "../../Kernel/platform/platform-rpipico/pico_ioctl.h"

#define ROOM 16384
static unsigned char in[ROOM + MAD_BUFFER_GUARD];
static short out[1152 * 2];
static struct mad_stream stream;
static struct mad_frame frame;
static struct mad_synth synth;

enum { GO, NEXT, BACK, QUIT, SEEK };

static int audio = -1, keys, screen, testing;
static int volume = 100;		/* in percent */
static long format;			/* what /dev/audio is set to */
static struct termios before;
static volatile sig_atomic_t stop;

static const char *name;
static long total, seconds;		/* length and place, in seconds. 0: not known */
static long jump;			/* where SEEK has to go */

static void on_signal(int n)
{
	stop = 1;
}

static void restore(void)
{
	if (keys)
		tcsetattr(0, TCSANOW, &before);
	keys = 0;
}

static void die(const char *what)
{
	restore();
	fprintf(stderr, "play: %s: %s\n", what, strerror(errno));
	exit(1);
}

static void open_audio(void)
{
	audio = open("/dev/audio", O_WRONLY);
	if (audio != -1)
		return;
	if (errno == EBUSY)
		fputs("play: something else is playing\n", stderr);
	else if (errno == ENOMEM)
		fputs("play: a program needs all the memory\n", stderr);
	else
		die("/dev/audio");
	exit(1);
}

/* Without waiting: a key, or 0. The cursor keys are C and D, after Esc or Esc [ */
static int key(int wait)
{
	static unsigned char esc;
	unsigned char c;
	struct termios t;
	int n;

	if (!keys)
		return 0;
	if (wait) {
		tcgetattr(0, &t);
		t.c_cc[VMIN] = 1;
		tcsetattr(0, TCSANOW, &t);
	}
	n = read(0, &c, 1);
	if (wait) {
		t.c_cc[VMIN] = 0;
		tcsetattr(0, TCSANOW, &t);
	}
	if (n != 1)
		return 0;
	if (c == 27 || (esc && (c == '[' || c == 'O'))) {
		esc = 1;
		return 0;
	}
	if (esc) {
		esc = 0;
		switch (c) {
		case 'A': return '+';
		case 'B': return '-';
		case 'C': return '>';
		case 'D': return '<';
		}
		return 0;
	}
	return c;
}

static void show(const char *what)
{
	static int width;
	char line[80];
	int n;

	if (!screen)
		return;
	n = sprintf(line, "%ld:%02ld", seconds / 60, seconds % 60);
	if (total)
		n += sprintf(line + n, " / %ld:%02ld", total / 60, total % 60);
	n += sprintf(line + n, "  %d%%  %s", volume, what);
	printf("\r%s%*s", line, width > n ? width - n : 0, "");
	fflush(stdout);
	width = n;
}

static void control(int what)
{
	ioctl(audio, PICOIOC_PCM, (void *)what);
}

/* The keys, after each piece */
static int look(void)
{
	static long shown = -1;
	int k;

	if (stop)
		return QUIT;
	if (seconds != shown) {
		shown = seconds;
		show("");
	}
	k = key(0);
again:
	switch (k) {
	case 'q':
		return QUIT;
	case 'n':
	case '\r':
	case '\n':
		return NEXT;
	case 'p':
		return BACK;
	case '>':
	case '<':
		jump = seconds + (k == '>' ? 10 : -10);
		if (jump < 0)
			jump = 0;
		return SEEK;
	case '+':
	case '=':
	case '-':
		volume += k == '-' ? -10 : 10;
		if (volume > 200)
			volume = 200;
		if (volume < 0)
			volume = 0;
		show("");
		break;
	case ' ':
		control(PCM_PAUSE);
		show("waits");
		do
			k = key(1);
		while (!k && !stop);
		control(PCM_GO);
		show("");
		if (stop)
			return QUIT;
		if (k != ' ')
			goto again;
	}
	return GO;
}

static int set_format(long rate, int channels)
{
	long f = rate | (channels == 1 ? PCM_MONO : 0);

	if (f == format)
		return 0;
	control(PCM_DRAIN);
	if (ioctl(audio, PICOIOC_PCM_RATE, (void *)f) == -1) {
		if (!stop)
			fprintf(stderr, "play: %s: %ld samples a second can not be played\n", name, rate);
		return -1;
	}
	format = f;
	return 0;
}

static int put(const void *what, int n)
{
	const char *p = what;
	int r;

	while (n && !stop) {
		r = write(audio, p, n);
		if (r == -1) {
			if (errno == EINTR)
				continue;
			die("/dev/audio");
		}
		p += r;
		n -= r;
	}
	return look();
}

static int loud(long s)			/* a sample of 16 bits */
{
	s = s * volume / 100;
	return s > 32767 ? 32767 : s < -32768 ? -32768 : s;
}

static unsigned long big(const unsigned char *p)
{
	return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | p[2] << 8 | p[3];
}

static unsigned long little(const unsigned char *p)
{
	return (unsigned long)p[3] << 24 | (unsigned long)p[2] << 16 | p[1] << 8 | p[0];
}

/* The first frame can say how many there are */
static unsigned long frames_said(void)
{
	const unsigned char *p = stream.this_frame, *end = stream.next_frame;

	for (end -= 12; p < end && p < stream.this_frame + 48; p++)
		if ((!memcmp(p, "Xing", 4) || !memcmp(p, "Info", 4)) && (p[7] & 1))
			return big(p + 8);
	return 0;
}

/* Where the music begins, or -1. Any file has bytes that look like the start of a frame,
 * so that four have to follow each other, or all there are up to the end */
static long find_music(int fd, long at)
{
	struct mad_header h, first;
	const unsigned char *next;
	long found = 0;
	int n, i, good;

	for (i = 0; i < 16 && !stop; i++, at += ROOM / 2) {
		if (lseek(fd, at, SEEK_SET) != at)
			break;
		n = read(fd, in, ROOM);
		if (n <= 0)
			break;
		memset(in + n, 0, MAD_BUFFER_GUARD);
		mad_stream_init(&stream);
		mad_stream_buffer(&stream, in, n + (n < ROOM ? MAD_BUFFER_GUARD : 0));
		mad_header_init(&h);
		good = 0;
		next = NULL;
		for (;;) {
			if (mad_header_decode(&h, &stream)) {
				if (!MAD_RECOVERABLE(stream.error))
					break;
				good = 0;
				continue;
			}
			/* Nobody has music in layer 1, but letters of games look like it */
			if (h.layer == MAD_LAYER_I) {
				good = 0;
				continue;
			}
			if (!good || stream.this_frame != next || h.layer != first.layer || h.samplerate != first.samplerate) {
				first = h;
				found = at + (stream.this_frame - in);
				good = 0;
			}
			next = stream.next_frame;
			if (++good == 4) {
				if (testing)
					printf("music from %ld: layer %d, %u Hz, %lu bit/s\n", found, first.layer, first.samplerate, first.bitrate);
				return found;
			}
		}
		if (n < ROOM)
			return good == 3 && next >= in + n - 128 ? found : -1;
	}
	return -1;
}

static int mp3(int fd, long size)
{
	unsigned char *h = in;
	long start = 0, bytes = 0, scale;
	unsigned long rate = 0, played = 0, said, per = 0;
	int n, left, i, r = GO, eof = 0, first = 1, channels, mute = 0;
	mad_fixed_t a, b;

	/* Pictures and the like come first */
	while (lseek(fd, start, SEEK_SET) == start && read(fd, h, 10) == 10 && !memcmp(h, "ID3", 3))
		start += 10 + ((long)(h[6] & 127) << 21 | (long)(h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127)) +
			(h[5] & 16 ? 10 : 0);
	start = find_music(fd, start);
	if (start == -1) {
		if (!stop)
			fprintf(stderr, "play: %s: no music in it\n", name);
		return stop ? QUIT : NEXT;
	}
	lseek(fd, start, SEEK_SET);
	mad_stream_init(&stream);
	mad_frame_init(&frame);
	mad_synth_init(&synth);
	while (r == GO) {
		if (!stream.buffer || stream.error == MAD_ERROR_BUFLEN) {
			if (eof)
				break;
			left = stream.next_frame ? stream.bufend - stream.next_frame : 0;
			if (left == ROOM)
				left = 0;
			memmove(in, stream.next_frame, left);
			n = read(fd, in + left, ROOM - left);
			if (n == -1) {
				if (errno == EINTR)
					n = 0;
				else {
					perror(name);
					break;
				}
			} else if (n == 0) {
				eof = 1;
				memset(in + left, 0, MAD_BUFFER_GUARD);
				n = MAD_BUFFER_GUARD;
			}
			mad_stream_buffer(&stream, in, left + n);
			stream.error = MAD_ERROR_NONE;
		}
		if (mad_frame_decode(&frame, &stream)) {
			if (stream.error == MAD_ERROR_BUFLEN)
				continue;
			if (!MAD_RECOVERABLE(stream.error))
				break;
			if (stop)
				r = QUIT;
			continue;
		}
		if (!rate) {
			rate = frame.header.samplerate;
			per = 32 * MAD_NSBSAMPLES(&frame.header);
			said = frames_said();
			bytes = said ? 0 : frame.header.bitrate / 8;
			if (said)
				total = said * per / rate;
			else if (bytes)
				total = (size - start) / bytes;
			if (total && !bytes)
				bytes = (size - start) / total;
			if (said && first) {
				/* It has no music */
				first = 0;
				continue;
			}
		}
		mad_synth_frame(&synth, &frame);
		channels = synth.pcm.channels;
		if (set_format(synth.pcm.samplerate, channels)) {
			r = NEXT;
			break;
		}
		if (mute) {
			/* After a jump the first ones need what came before them */
			mute--;
			continue;
		}
		scale = volume * 1024L / 100;
		for (i = 0; i < synth.pcm.length; i++) {
			a = (synth.pcm.samples[0][i] >> 11) * scale;	/* 17 and 11 bits */
			a = (a + (1 << 11)) >> 12;
			if (a > 32767)
				a = 32767;
			if (a < -32768)
				a = -32768;
			if (channels == 1) {
				out[i] = a;
				continue;
			}
			b = (synth.pcm.samples[1][i] >> 11) * scale;
			b = (b + (1 << 11)) >> 12;
			if (b > 32767)
				b = 32767;
			if (b < -32768)
				b = -32768;
			out[2 * i] = a;
			out[2 * i + 1] = b;
		}
		played += synth.pcm.length;
		seconds = played / rate;
		r = put(out, synth.pcm.length * 2 * channels);
		if (r == SEEK) {
			r = GO;
			if (bytes && (!total || jump < total)) {
				control(PCM_FLUSH);
				lseek(fd, start + jump * bytes, SEEK_SET);
				played = jump * rate;
				mad_stream_finish(&stream);
				mad_stream_init(&stream);
				mad_frame_mute(&frame);
				mad_synth_mute(&synth);
				eof = 0;
				mute = 2;
			} else if (total && jump >= total)
				r = NEXT;
		}
	}
	mad_frame_finish(&frame);
	mad_stream_finish(&stream);
	if (!rate)
		fprintf(stderr, "play: %s: no music in it\n", name);
	return r;
}

static int wav(int fd)
{
	unsigned char *h = in;
	long at = 12, start = 0, length = 0, done = 0, rate = 0, n;
	int channels = 0, bits = 0, size, r = GO, i, k;

	while (lseek(fd, at, SEEK_SET) == at && read(fd, h, 8) == 8) {
		n = little(h + 4);
		if (!memcmp(h, "data", 4)) {
			start = at + 8;
			length = n;
			break;
		}
		if (!memcmp(h, "fmt ", 4) && read(fd, h + 8, 16) == 16) {
			channels = h[10];
			rate = little(h + 12);
			bits = h[22];
			if (h[8] != 1 && !(h[8] == 0xFE && h[9] == 0xFF))
				bits = 0;
		}
		if (n < 0)
			break;
		at += 8 + n + (n & 1);
	}
	if (!start || !rate || (channels != 1 && channels != 2) || (bits != 8 && bits != 16)) {
		fprintf(stderr, "play: %s: not a WAV of this kind: 8 or 16 bits, one or two channels\n", name);
		return NEXT;
	}
	if (set_format(rate, channels))
		return NEXT;
	size = channels * bits / 8;
	total = length / size / rate;
	while (r == GO && done < length) {
		n = length - done > 2048 ? 2048 : length - done;
		n = read(fd, h, n);
		if (n < size)
			break;
		n -= n % size;
		done += n;
		k = bits == 8 ? n : n / 2;
		for (i = 0; i < k; i++)
			out[i] = loud(bits == 8 ? (h[i] - 128) * 256L : (short)(h[2 * i] | h[2 * i + 1] << 8));
		seconds = done / size / rate;
		r = put(out, k * 2);
		if (r == SEEK) {
			r = GO;
			control(PCM_FLUSH);
			done = jump * rate * size;
			if (done > length || jump > total)
				r = NEXT;
			else
				lseek(fd, start + done, SEEK_SET);
		}
	}
	return r;
}

static int play(const char *file)
{
	struct stat st;
	int fd = open(file, O_RDONLY), r;
	const char *p = strrchr(file, '/');

	name = p ? p + 1 : file;
	total = seconds = 0;
	if (fd == -1 || fstat(fd, &st) == -1) {
		fprintf(stderr, "play: %s: %s\n", file, strerror(errno));
		if (fd != -1)
			close(fd);
		return NEXT;
	}
	memset(in, 0, 12);
	if (screen)
		printf("%s\n", name);
	read(fd, in, 12);
	if (!memcmp(in, "RIFF", 4) && !memcmp(in + 8, "WAVE", 4))
		r = wav(fd);
	else if (!memcmp(in, "fLaC", 4) || !memcmp(in, "OggS", 4) || !memcmp(in, "MThd", 4)) {
		fprintf(stderr, "play: %s: only MP3 and WAV can be played\n", name);
		r = NEXT;
	} else
		r = mp3(fd, st.st_size);
	close(fd);
	if (r != GO)
		control(PCM_FLUSH);
	if (screen)
		putchar('\n');
	return r;
}

int main(int argc, char **argv)
{
	struct termios t;
	int c, i, r, bad = 0;

	while ((c = getopt(argc, argv, "tv:")) != -1)
		if (c == 'v')
			volume = atoi(optarg);
		else if (c == 't')
			testing = 1;
		else
			bad = 1;
	if (bad || optind == argc || volume < 0 || volume > 200) {
		fputs("play [-v volume] file...\n"
			"MP3 and WAV. The volume is in percent, up to 200\n"
			"space  wait, and go on       n p    next, the one before\n"
			"< >    10 seconds back, on   + -    louder, softer\n"
			"q      quit                  the cursor keys work too\n", stderr);
		return 1;
	}
	open_audio();
	format = 44100;
	screen = isatty(1);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	if (isatty(0) && tcgetattr(0, &before) == 0) {
		t = before;
		t.c_lflag &= ~(ICANON | ECHO);
		t.c_cc[VMIN] = 0;
		t.c_cc[VTIME] = 0;
		keys = 1;
		tcsetattr(0, TCSANOW, &t);
	}
	for (i = optind; i < argc; i++) {
		r = play(argv[i]);
		if (r == QUIT)
			break;
		if (r == BACK)
			i -= i > optind && seconds < 3 ? 2 : 1;
	}
	if (i == argc)
		control(PCM_DRAIN);
	if (testing)
		printf("gaps: %d\n", ioctl(audio, PICOIOC_PCM, (void *)PCM_GAPS));
	close(audio);
	restore();
	return 0;
}
