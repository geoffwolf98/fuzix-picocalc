/*
 *	Kernel message log, see klog.h
 */

#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdbool.h>
#include <devsys.h>
#include "klog.h"

static uint8_t ring[KLOG_SIZE];
static volatile uint32_t head;		/* bytes ever logged */

/* May be called from an interrupt */
void klog_putc(uint8_t c)
{
	irqflags_t irq = di();

	ring[head & (KLOG_SIZE - 1)] = c;
	head++;
	irqrestore(irq);
}

int klog_sys_read(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag)
{
	uint32_t end = head, pos, n;

	if (minor != KLOG_MINOR)
		return sys_read(minor, rawflag, flag);

	/* Offset 0 is the oldest byte we still have */
	pos = (end > KLOG_SIZE ? end - KLOG_SIZE : 0) + udata.u_offset;
	if (udata.u_offset >= KLOG_SIZE || pos >= end)
		return 0;
	n = end - pos;
	if (n > udata.u_count)
		n = udata.u_count;
	/* Up to the end of the ring, the caller will be back for the rest */
	pos &= KLOG_SIZE - 1;
	if (n > KLOG_SIZE - pos)
		n = KLOG_SIZE - pos;
	if (uput(ring + pos, udata.u_base, n))
		return -1;
	return umove(n);	/* moves the file offset on */
}

/* A program has something to say: only text. The mode of /dev/klog lets only root */
int klog_sys_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag)
{
	uint8_t part[32];
	uint_fast16_t left, n, i;

	if (minor != KLOG_MINOR)
		return sys_write(minor, rawflag, flag);
	left = udata.u_count;
	while (left) {
		n = left > sizeof(part) ? sizeof(part) : left;
		if (uget(udata.u_base, part, n))
			return -1;
		for (i = 0; i < n; i++)
			klog_putc((part[i] >= ' ' && part[i] < 127) || part[i] == '\n' ? part[i] : '?');
		udata.u_base += n;
		left -= n;
	}
	return udata.u_count;
}

#ifdef CONFIG_SD_FATIMG

#define SLOT_BYTES	(KLOG_SLOT * 512UL)

static const char title[] = "== FUZIX boot ";	/* then 5 digits */
#define TITLE_LEN	(sizeof(title) - 1)

static bool active;
static uint8_t sec[512];		/* the sector being filled */
static uint32_t base;			/* first sector of our slot */
static uint32_t wpos;			/* write position in the slot */
static uint32_t tail;			/* bytes taken from the ring */

static void blank(void)
{
	memset(sec, ' ', sizeof(sec));
	sec[sizeof(sec) - 1] = '\n';
}

static bool put_sector(void)
{
	/* On any error give up for good: the error itself gets logged, and
	   trying again would never end */
	if (!fatimg_log_io(base + (wpos >> 9), sec, false))
		active = false;
	return active;
}

/* Boot number of the slot in sec, 0 if it is unused */
static uint32_t slot_number(void)
{
	uint32_t n = 0;
	uint_fast8_t i;

	if (memcmp(sec, title, TITLE_LEN))
		return 0;
	for (i = 0; i < 5; i++) {
		uint8_t c = sec[TITLE_LEN + i];
		if (c < '0' || c > '9')
			return 0;
		n = n * 10 + c - '0';
	}
	return n;
}

void klog_start(uint32_t sectors)
{
	uint32_t s, n, oldest = 0xFFFFFFFFUL, newest = 0;
	uint_fast8_t i;

	for (s = 0; s + KLOG_SLOT <= sectors; s += KLOG_SLOT) {
		if (!fatimg_log_io(s, sec, true))
			return;
		n = slot_number();
		if (n < oldest) {
			oldest = n;
			base = s;
		}
		if (n > newest)
			newest = n;
	}
	if (oldest == 0xFFFFFFFFUL)
		return;			/* too small for even one slot */

	active = true;
	blank();
	for (wpos = 0; wpos < SLOT_BYTES; wpos += 512)
		if (!put_sector())
			return;

	n = newest + 1;
	memcpy(sec, title, TITLE_LEN);
	for (i = 5; i; i--) {
		sec[TITLE_LEN + i - 1] = '0' + n % 10;
		n /= 10;
	}
	memcpy(sec + TITLE_LEN + 5, " ==\n", 4);
	wpos = TITLE_LEN + 9;
}

void klog_flush(void)
{
	static bool busy;
	uint32_t end = head;

	if (!active || busy || tail == end)
		return;
	busy = true;

	if (end - tail > KLOG_SIZE)
		tail = end - KLOG_SIZE;
	while (tail != end) {
		sec[wpos & 511] = ring[tail & (KLOG_SIZE - 1)];
		tail++;
		if ((wpos & 511) == 511) {
			if (!put_sector())
				goto out;
			blank();
		}
		/* When the slot is full keep the first 4K, with the boot
		   messages, and go round the rest */
		if (++wpos == SLOT_BYTES)
			wpos = 4096;
	}
	if (wpos & 511)
		put_sector();
out:
	busy = false;
}

#else

void klog_flush(void)
{
}

#endif
