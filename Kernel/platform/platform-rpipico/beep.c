/* The PicoCalc speaker: a short beep for each key, if asked for */
/* These come first, as the kernel has a panic() of its own */
#include <pico/stdlib.h>
#include <hardware/pwm.h>
#include <hardware/clocks.h>
#include <kernel.h>
#include <kdata.h>
#include "pico_ioctl.h"
#include "beep.h"

/* Both are on the same PWM slice */
#define AUDIO_PIN_L	26
#define AUDIO_PIN_R	27

#define BEEP_HZ		1200
#define BEEP_STEPS	1000		/* in one cycle of the tone */
#define BEEP_LEVEL	(BEEP_STEPS / 8) /* half would be the loudest */
#define KEY_TICKS	(TICKSPERSEC / 50)
#define LONG_TICKS	(TICKSPERSEC / 8)
#define LOW_HZ		300
#define LOW_STEPS	(BEEP_STEPS * 4) /* the divider only goes up to 255 */
#define LOW_TICKS	(TICKSPERSEC / 2)

static uint8_t key_beep;
static uint8_t ready;
static uint8_t ticks_left;
static uint8_t notes_left;

/* There is a network: two short high notes, unlike any other sound here */
#define PING_HZ		2400
#define PING_TICKS	(TICKSPERSEC / 20)

/* The pins are left alone until the first beep */
static void beep_setup(void)
{
	uint_fast8_t slice = pwm_gpio_to_slice_num(AUDIO_PIN_L);
	pwm_config c = pwm_get_default_config();

	pwm_config_set_clkdiv_int(&c, clock_get_hz(clk_sys) / (BEEP_HZ * BEEP_STEPS));
	pwm_config_set_wrap(&c, BEEP_STEPS - 1);
	pwm_init(slice, &c, true);
	pwm_set_both_levels(slice, 0, 0);
	gpio_set_function(AUDIO_PIN_L, GPIO_FUNC_PWM);
	gpio_set_function(AUDIO_PIN_R, GPIO_FUNC_PWM);
	ready = 1;
}

static void set_steps(uint_fast16_t hz, uint_fast16_t steps)
{
	uint_fast8_t slice = pwm_gpio_to_slice_num(AUDIO_PIN_L);

	pwm_set_wrap(slice, steps - 1);
	pwm_set_clkdiv_int_frac(slice, clock_get_hz(clk_sys) / (hz * steps), 0);
}

static void set_tone(uint_fast16_t hz)
{
	set_steps(hz, BEEP_STEPS);
}

static void beep_start(uint_fast8_t ticks)
{
	irqflags_t irq = di();
	if (!ready)
		beep_setup();
	set_tone(BEEP_HZ);
	notes_left = 0;
	pwm_set_both_levels(pwm_gpio_to_slice_num(AUDIO_PIN_L), BEEP_LEVEL, BEEP_LEVEL);
	ticks_left = ticks;
	irqrestore(irq);
}

static void beep_low(void)
{
	irqflags_t irq = di();
	beep_start(LOW_TICKS);
	set_steps(LOW_HZ, LOW_STEPS);
	pwm_set_both_levels(pwm_gpio_to_slice_num(AUDIO_PIN_L), LOW_STEPS / 8, LOW_STEPS / 8);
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
		beep_start(LONG_TICKS);
		return 0;
	case BEEP_LOW:
		beep_low();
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
		beep_start(KEY_TICKS);
}

/* The same, when the network is there. Silent after "beep off" */
void beep_network(void)
{
	if (!key_beep)
		return;
	beep_start(PING_TICKS);
	set_tone(PING_HZ);
	notes_left = 2;
}

/* From the timer interrupt, every time */
void beep_tick(void)
{
	uint_fast8_t slice = pwm_gpio_to_slice_num(AUDIO_PIN_L);

	if (notes_left && ticks_left == 1) {
		/* a silence, then the second note, higher */
		notes_left--;
		ticks_left = PING_TICKS + 1;
		if (notes_left)
			pwm_set_both_levels(slice, 0, 0);
		else {
			set_tone(PING_HZ * 3 / 2);
			pwm_set_both_levels(slice, BEEP_LEVEL, BEEP_LEVEL);
		}
	}
	if (ticks_left && !--ticks_left)
		pwm_set_both_levels(pwm_gpio_to_slice_num(AUDIO_PIN_L), 0, 0);
}
