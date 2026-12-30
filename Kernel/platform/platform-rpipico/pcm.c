/*
 * /dev/audio: recorded sound, for one program at a time. It writes samples of 16 bits,
 * lowest byte first, left before right. They go to a ring of 32 KB, 186 ms of 44100 Hz
 * stereo, from where the second core takes them (sound_sample() in beep.c).
 *
 * The ring is borrowed from the memory of the programs while the device is open. A
 * program that has to fill it gets its turn as soon as there is room, before all
 * others: a turn of another one can last half a second. As it only is before them when
 * it waited for room, it can not keep them away.
 */
#include <pico/stdlib.h>
#include <hardware/clocks.h>
#include <hardware/sync.h>
#include <kernel.h>
#include <kdata.h>
#include <devsys.h>
#include "globals.h"
#include "klog.h"
#include "pico_ioctl.h"
#include "pcm.h"

struct pcm pcm;

static void pcm_setup(void)
{
	uint32_t n;

	pcm.clock = clock_get_hz(clk_sys);
	/* Slower than this one would hear the PWM */
	for (pcm.hold = 1; pcm.rate * pcm.hold < 32000; pcm.hold++);
	n = pcm.rate * pcm.hold;
	n = (pcm.clock + n / 2) / n;
	pcm.half = n / 2;
	sound_steps(n);
}

/* Nothing is taken from the ring after this */
static void pcm_stop(void)
{
	pcm.run = 0;
	busy_wait_us(100);
}

int pcm_open(uint_fast8_t minor, uint16_t flag)
{
	used(flag);
	if (minor != PCM_MINOR)
		return 0;
	if (pcm.on) {
		udata.u_error = EBUSY;
		return -1;
	}
	pcm.ring = pagemap_borrow(PCM_BLOCKS);
	if (!pcm.ring) {
		udata.u_error = ENOMEM;
		return -1;
	}
	pcm.rd = pcm.wr = pcm.gaps = 0;
	pcm.run = pcm.drain = pcm.paused = pcm.waiting = pcm.mono = 0;
	pcm.rate = 44100;
	first_proc = udata.u_ptab;
	pcm_setup();
	pcm.on = 1;
	sound_on();
	return 0;
}

int pcm_close(uint_fast8_t minor)
{
	if (minor != PCM_MINOR)
		return sys_close(minor);
	if (!pcm.on)
		return 0;
	pcm_stop();
	pcm.on = 0;
	first_proc = NULL;
	first_turn = 0;
	pagemap_return(PCM_BLOCKS);
	return 0;
}

static int pcm_wait(uint_fast8_t flag)
{
	int r;

	pcm.waiting = 1;
	r = psleep_flags(&pcm, flag);
	pcm.waiting = 0;
	return r;
}

int pcm_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag)
{
	uint32_t done = 0, n, at;

	if (minor != PCM_MINOR)
		return klog_sys_write(minor, rawflag, flag);
	if (udata.u_count & (pcm.mono ? 1 : 3)) {
		udata.u_error = EINVAL;
		return -1;
	}
	first_proc = udata.u_ptab;
	pcm.drain = 0;
	while (done < udata.u_count) {
		at = pcm.wr % PCM_SIZE;
		n = PCM_SIZE - (pcm.wr - pcm.rd);
		if (!n) {
			if (pcm_wait(flag)) {
				if (!done)
					return -1;
				udata.u_error = 0;
				break;
			}
			continue;
		}
		if (n > PCM_SIZE - at)
			n = PCM_SIZE - at;
		if (n > udata.u_count - done)
			n = udata.u_count - done;
		if (uget(udata.u_base + done, pcm.ring + at, n)) {
			udata.u_error = EFAULT;
			return -1;
		}
		__dmb();
		pcm.wr += n;
		done += n;
	}
	return done;
}

int pcm_ioctl(uint_fast8_t minor, uarg_t request, char *data)
{
	uint32_t n = (uint32_t)data;

	if (minor != PCM_MINOR)
		return sys_ioctl(minor, request, data);
	if (request == PICOIOC_PCM_RATE) {
		if ((n & ~PCM_MONO) < 8000 || (n & ~PCM_MONO) > 48000)
			goto bad;
		if (pcm.rd != pcm.wr) {
			udata.u_error = EBUSY;
			return -1;
		}
		pcm.mono = !!(n & PCM_MONO);
		pcm.rd = pcm.wr = 0;
		pcm.rate = n & ~PCM_MONO;
		pcm_setup();
		return 0;
	}
	if (request != PICOIOC_PCM)
		goto bad;
	switch (n) {
	case PCM_DRAIN:
		pcm.drain = 1;
		while (pcm.rd != pcm.wr)
			if (pcm_wait(0))
				return -1;
		return 0;
	case PCM_FLUSH:
		pcm_stop();
		pcm.rd = pcm.wr = 0;
		return 0;
	case PCM_PAUSE:
		pcm.paused = 1;
		pcm.run = 0;
		return 0;
	case PCM_GO:
		pcm.paused = 0;
		return 0;
	case PCM_GAPS:
		return pcm.gaps;
	case PCM_LEFT:
		return pcm.wr - pcm.rd;
	}
bad:
	udata.u_error = EINVAL;
	return -1;
}

/* From the timer interrupt, 200 times a second */
void pcm_tick(void)
{
	uint32_t left;

	if (!pcm.on)
		return;
	if (pcm.clock != clock_get_hz(clk_sys))
		pcm_setup();
	left = pcm.wr - pcm.rd;
	/* First there has to be some. After a gap too */
	if (!pcm.run && !pcm.paused && left && (pcm.drain || left >= PCM_SIZE / 2))
		pcm.run = 1;
	if (pcm.waiting && (pcm.drain ? !left : left <= PCM_SIZE / 4 * 3)) {
		wakeup(&pcm);
		first_turn = 1;
		runticks = MAXTICKS;
	}
}
