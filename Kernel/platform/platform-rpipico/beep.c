/*
 * The PicoCalc speaker: beeps, and the sounds of a BBC Micro. That had a chip with
 * three tones and a noise, and its system played notes from a queue for each, with
 * envelopes. Here the second core is the chip: on each turn of the PWM it makes one
 * sample, 36600 a second at 150 MHz. All else is done by the timer interrupt.
 */
/* These come first, as the kernel has a panic() of its own */
#include <pico/stdlib.h>
#include <hardware/pwm.h>
#include <hardware/clocks.h>
#include <hardware/irq.h>
#include <kernel.h>
#include <kdata.h>
#include "pico_ioctl.h"
#include "beep.h"
#include "pcm.h"

/* Both are on the same PWM slice */
#define AUDIO_PIN_L	26
#define AUDIO_PIN_R	27
#define SLICE		5
#define STEPS		4096		/* in one turn of the PWM, without music */

#define BEEP_HZ		1200
#define BEEP_LEVEL	1500		/* about as loud as two of the notes */
#define KEY_TICKS	(TICKSPERSEC / 50)
#define LONG_TICKS	(TICKSPERSEC / 8)
#define LOW_HZ		300
#define LOW_TICKS	(TICKSPERSEC / 2)

static uint8_t key_beep;
static uint8_t ready;
static uint8_t ticks_left;
static uint8_t notes_left;
static uint8_t busy;		/* something is to be done at each tick */

/* There is a network: two short high notes, unlike any other sound here */
#define PING_HZ		2400
#define PING_TICKS	(TICKSPERSEC / 20)

/* What the second core plays: the noise, three tones and the beep */
#define NOISE	0
#define BEEPER	4
static struct {
	uint32_t phase;
	volatile uint32_t step;
	volatile uint32_t level;
} voice[5];
static uint32_t shift = 1;		/* 15 bits, for the noise */
static volatile uint8_t white;
static volatile uint16_t steps = STEPS;	/* in one turn of the PWM now */
static volatile uint16_t middle;	/* where silence is: 0 without music */

/* In RAM, all that the second core runs in an interrupt is */
static void __not_in_flash_func(sound_sample)(void)
{
	uint32_t i, was, sum = 0, top = steps - 1, l, r;
	static int32_t left, right, left_over, right_over;
	static uint8_t held;

	pwm_hw->intr = 1 << SLICE;
	for (i = 1; i < 5; i++) {
		voice[i].phase += voice[i].step;
		if (voice[i].phase >> 31)
			sum += voice[i].level;
	}
	was = voice[NOISE].phase;
	voice[NOISE].phase += voice[NOISE].step;
	if (voice[NOISE].phase < was) {
		/* As in the chip: one bit in 15 goes round, or it looks random */
		uint32_t bit = white ? (shift ^ shift >> 1) & 1 : shift & 1;
		shift = shift >> 1 | bit << 14;
	}
	if (shift & 1)
		sum += voice[NOISE].level;
	if (!middle && !pcm.on) {
		if (sum > top)
			sum = top;
		pwm_hw->slice[SLICE].cc = sum << 16 | sum;
		return;
	}
	/* Music goes both ways from the middle. That is reached slowly, or it clicks */
	if (pcm.on && middle != pcm.half)
		middle += middle < pcm.half ? 1 : -1;
	else if (!pcm.on)
		middle--;
	else if (!pcm.run)
		left = right = 0;
	else if (++held >= pcm.hold) {
		uint32_t rd = pcm.rd;

		held = 0;
		if (rd == pcm.wr) {
			pcm.run = 0;
			if (!pcm.drain)
				pcm.gaps++;
		} else {
			const int16_t *s = (const int16_t *)(pcm.ring + rd % PCM_SIZE);

			left = s[0];
			right = pcm.mono ? left : s[1];
			pcm.rd = rd + (pcm.mono ? 2 : 4);
		}
	}
	if (!pcm.on)
		left = right = 0;
	/* What a step is too coarse for goes to the next sample: less noise */
	left_over += left * pcm.half;
	right_over += right * pcm.half;
	l = middle + (left_over >> 15) + sum;
	r = middle + (right_over >> 15) + sum;
	left_over &= 0x7fff;
	right_over &= 0x7fff;
	if ((int32_t)l < 0)
		l = 0;
	if ((int32_t)r < 0)
		r = 0;
	if (l > top)
		l = top;
	if (r > top)
		r = top;
	pwm_hw->slice[SLICE].cc = r << 16 | l;
}

/* For a rate of samples */
void sound_steps(uint32_t n)
{
	steps = n;
	if (ready)
		pwm_set_wrap(SLICE, n - 1);
}

/* On the second core, when it starts */
void sound_core1(void)
{
	irq_set_exclusive_handler(PWM_DEFAULT_IRQ_NUM(), sound_sample);
	irq_set_enabled(PWM_DEFAULT_IRQ_NUM(), true);
}

/* The pins are left alone until the first sound */
static void beep_setup(void)
{
	pwm_config c = pwm_get_default_config();

	pwm_config_set_wrap(&c, steps - 1);
	pwm_init(SLICE, &c, true);
	pwm_set_both_levels(SLICE, 0, 0);
	gpio_set_function(AUDIO_PIN_L, GPIO_FUNC_PWM);
	gpio_set_function(AUDIO_PIN_R, GPIO_FUNC_PWM);
	ready = 1;
}

/* How far a tone goes in a sample, as 32 bits of a wave. In 1/64 Hz, and the clock
   can change */
static uint32_t step_of(uint32_t hz64)
{
	uint32_t k = ((uint64_t)steps << 34) / clock_get_hz(clk_sys);

	return (uint64_t)hz64 * k >> 8;
}

/* A quarter of a semitone each, from the B below 123 Hz. 53 is the C in the middle */
static const uint16_t low_octave[48] = {
	7789, 7902, 8017, 8134, 8252, 8372, 8494, 8617, 8743, 8870, 8999, 9130,
	9263, 9397, 9534, 9673, 9813, 9956, 10101, 10248, 10397, 10548, 10702, 10857,
	11015, 11175, 11338, 11503, 11670, 11840, 12012, 12187, 12364, 12544, 12726, 12911,
	13099, 13290, 13483, 13679, 13878, 14080, 14285, 14493, 14703, 14917, 15134, 15354,
};

/* 2 dB from one to the next. All four of the loudest just fit */
static const uint16_t levels[16] = {
	0, 41, 51, 65, 81, 102, 129, 162, 204, 257, 324, 408,
	513, 646, 813, 1024,
};

#define QUEUE	5
#define FOREVER	0xffff

struct note {
	int8_t level;		/* 0 to -15, or the number of an envelope */
	uint8_t pitch;
	uint8_t length;		/* in 1/20 s, 255 is forever */
	uint8_t flags;
};

static struct channel {
	struct note queue[QUEUE];
	uint8_t count;
	uint8_t playing;
	uint8_t pitch;		/* of the note */
	uint8_t bend;		/* and what the envelope adds */
	uint8_t envelope;	/* its number, or 0 */
	uint8_t phase;		/* of the loudness: attack, decay, sustain, release */
	uint8_t section;	/* of the pitch: 0 to 2, or 3 if that has ended */
	uint8_t bends;		/* steps done in that */
	uint8_t wait;		/* ticks to the next step */
	int8_t loud;		/* 0 to 126 */
	uint16_t left;		/* ticks */
} channels[4];

static struct envelope {
	uint8_t step;		/* 1/100 s. 128: the pitch is not repeated */
	int8_t bend[3];
	uint8_t bends[3];
	int8_t change[4];	/* of the loudness in a step, for each phase */
	uint8_t goal[2];	/* for the end of the first two */
} envelopes[16];

static uint16_t player;		/* who made the last sound */

static void silence(struct channel *c)
{
	c->playing = 0;
	c->envelope = 0;
	c->loud = 0;
}

static void envelope_step(struct channel *c)
{
	const struct envelope *e = envelopes + c->envelope - 1;
	int loud = c->loud, change = e->change[c->phase], goal, i;

	c->wait = (e->step & 127 ? e->step & 127 : 1) * (TICKSPERSEC / 100);
	/* The pitch. A section without steps takes no time */
	for (i = 0; i < 4 && c->section < 3 && c->bends >= e->bends[c->section]; i++) {
		c->bends = 0;
		if (++c->section == 3 && !(e->step & 128)) {
			c->section = 0;
			c->bend = 0;
		}
	}
	if (c->section < 3 && c->bends < e->bends[c->section]) {
		c->bend += e->bend[c->section];
		c->bends++;
	}
	/* The loudness */
	loud += change;
	if (loud > 126)
		loud = 126;
	if (loud < 0)
		loud = 0;
	if (c->phase < 2) {
		goal = e->goal[c->phase];
		if (goal > 126)
			goal = 126;
		if (change > 0 || (change == 0 && c->phase == 0) ? loud >= goal : loud <= goal) {
			loud = goal;
			c->phase++;
		}
	} else if (c->phase == 3 && loud == 0) {
		silence(c);
		return;
	}
	c->loud = loud;
}

static void next_note(struct channel *c)
{
	struct note n = c->queue[0];
	uint_fast8_t i;

	c->count--;
	for (i = 0; i < c->count; i++)
		c->queue[i] = c->queue[i + 1];
	c->left = n.length == 255 ? FOREVER : n.length * (TICKSPERSEC / 20);
	if (n.flags & SOUND_HOLD) {
		/* Only its length counts: what was there can fade out */
		if (c->playing && c->envelope)
			c->phase = 3;
		else
			silence(c);
		c->playing = 1;
		return;
	}
	silence(c);
	c->playing = 1;
	c->pitch = n.pitch;
	c->bend = 0;
	if (n.level > 0) {
		c->envelope = ((n.level - 1) & 15) + 1;
		c->phase = c->section = c->bends = 0;
		envelope_step(c);
	} else
		c->loud = n.level < -15 ? 127 : -n.level * 8;
}

static bool over(struct channel *c)
{
	return !c->playing || c->left == 0;
}

/* What the second core has to play now */
static void set_voices(void)
{
	struct channel *c;
	uint32_t hz64 = 0, step;
	uint_fast8_t i, p;

	for (i = 1; i < 4; i++) {
		c = channels + i;
		p = c->pitch + c->bend;
		step = step_of((uint32_t)low_octave[p % 48] << (p / 48));
		if (i == 1)
			hz64 = step;
		voice[i].step = step;
		voice[i].level = levels[c->loud >> 3];
	}
	c = channels;
	p = c->pitch + c->bend;
	white = p & 4;
	/* 3 and 7 go with the pitch of channel 1 */
	voice[NOISE].step = (p & 3) == 3 ? hz64 : step_of(64 * 7812 >> (p & 3));
	voice[NOISE].level = levels[c->loud >> 3];
}

/* The PWM only asks for samples while there is something to hear */
static void set_running(bool on)
{
	if (on && !ready)
		beep_setup();
	if (!ready)
		return;
	pwm_set_irq_enabled(SLICE, on);
	if (!on)
		pwm_set_both_levels(SLICE, 0, 0);
	busy = on;
}

void sound_on(void)
{
	irqflags_t irq = di();

	if (!busy)
		set_running(true);
	irqrestore(irq);
}

static void __noinline sound_tick(void)
{
	struct channel *c, *d;
	uint_fast8_t i, n, s;
	bool any = ticks_left != 0 || pcm.on || middle, forever = false;
	static uint8_t second;

	/* Notes that wait for each other start when there are enough of them */
	for (c = channels; c < channels + 4; c++) {
		if (!c->count || !(s = c->queue[0].flags & SOUND_SYNC(3)) || !over(c))
			continue;
		for (n = 0, d = channels; d < channels + 4; d++)
			n += d->count && over(d) && (d->queue[0].flags & SOUND_SYNC(3)) == s;
		if (n > s / SOUND_SYNC(1))
			for (d = channels; d < channels + 4; d++)
				if (d->count && over(d) && (d->queue[0].flags & SOUND_SYNC(3)) == s)
					d->queue[0].flags &= ~SOUND_SYNC(3);
	}
	for (i = 0; i < 4; i++) {
		c = channels + i;
		if (over(c) && c->count && !(c->queue[0].flags & SOUND_SYNC(3)))
			next_note(c);
		else if (c->playing) {
			if (c->left == 0) {
				/* Nothing comes after it */
				if (!c->envelope)
					silence(c);
				else
					c->phase = 3;
			}
			if (c->envelope && --c->wait == 0)
				envelope_step(c);
		}
		if (c->left && c->left != FOREVER)
			c->left--;
		if (c->playing || c->count)
			any = true;
		if (c->playing && (c->left == FOREVER || c->left == 0) || c->count)
			forever = true;
	}
	set_voices();
	if (forever && ++second == TICKSPERSEC) {
		/* Its program has ended, maybe with an error */
		ptptr p;

		second = 0;
		for (p = ptab; p < ptab_end; p++)
			if (p->p_status != P_EMPTY && p->p_status != P_ZOMBIE && p->p_pid == player)
				break;
		if (p == ptab_end)
			for (c = channels; c < channels + 4; c++) {
				silence(c);
				c->count = 0;
			}
	}
	if (!any)
		set_running(false);
}

int sound_ioctl(const uint8_t *data)
{
	struct sound s;
	struct channel *c;
	struct note *n;
	irqflags_t irq;

	if (valaddr_r(data, sizeof(s)) != sizeof(s)) {
		udata.u_error = EFAULT;
		return -1;
	}
	memcpy(&s, data, sizeof(s));
	c = channels + (s.a[0] & 3);
	switch (s.what) {
	case SOUND_OFF:
		irq = di();
		for (c = channels; c < channels + 4; c++) {
			silence(c);
			c->count = 0;
		}
		irqrestore(irq);
		return 0;
	case SOUND_ENVELOPE:
		if (s.a[0] < 1 || s.a[0] > 16)
			break;
		irq = di();
		memcpy(envelopes + s.a[0] - 1, s.a + 1, sizeof(struct envelope));
		irqrestore(irq);
		return 0;
	case SOUND_ROOM:
		return QUEUE - c->count;
	case SOUND_NOTE:
		irq = di();
		if (s.a[4] & SOUND_NOW) {
			silence(c);
			c->count = 0;
		}
		if (c->count == QUEUE) {
			irqrestore(irq);
			udata.u_error = EAGAIN;
			return -1;
		}
		n = c->queue + c->count++;
		n->level = s.a[1];
		n->pitch = s.a[2];
		n->length = s.a[3];
		n->flags = s.a[4];
		player = udata.u_ptab->p_pid;
		if (!busy)
			set_running(true);
		irqrestore(irq);
		return 0;
	}
	udata.u_error = EINVAL;
	return -1;
}

static void set_tone(uint_fast16_t hz)
{
	voice[BEEPER].step = step_of(hz * 64);
	voice[BEEPER].level = BEEP_LEVEL;
}

static void beep_start(uint_fast16_t hz, uint_fast8_t ticks)
{
	irqflags_t irq = di();
	set_tone(hz);
	notes_left = 0;
	ticks_left = ticks;
	if (!busy)
		set_running(true);
	irqrestore(irq);
}

int beep_ioctl(int what)
{
	switch (what) {
	case BEEP_OFF:
	case BEEP_ON:
		key_beep = what;
		return 0;
	case BEEP_ONCE:
		beep_start(BEEP_HZ, LONG_TICKS);
		return 0;
	case BEEP_LOW:
		beep_start(LOW_HZ, LOW_TICKS);
		return 0;
	case BEEP_STATE:
		return key_beep;
	}
	udata.u_error = EINVAL;
	return -1;
}

/* From the timer interrupt, when a key is pressed */
void beep_key(void)
{
	if (key_beep)
		beep_start(BEEP_HZ, KEY_TICKS);
}

/* The same, when the network is there. Silent after "beep off" */
void beep_network(void)
{
	if (!key_beep)
		return;
	beep_start(PING_HZ, PING_TICKS);
	notes_left = 2;
}

/* From the timer interrupt, every time */
void beep_tick(void)
{
	if (!busy)
		return;
	pcm_tick();
	if (!pcm.on && !middle && steps != STEPS)
		sound_steps(STEPS);
	if (notes_left && ticks_left == 1) {
		/* a silence, then the second note, higher */
		notes_left--;
		ticks_left = PING_TICKS + 1;
		if (notes_left)
			voice[BEEPER].level = 0;
		else
			set_tone(PING_HZ * 3 / 2);
	}
	if (ticks_left && !--ticks_left)
		voice[BEEPER].level = 0;
	sound_tick();
}
