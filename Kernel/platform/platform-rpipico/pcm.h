#ifndef PCM_H
#define PCM_H

#define PCM_BLOCKS	8		/* of 4 KB, from the memory of the programs */
#define PCM_SIZE	(PCM_BLOCKS * 4096)
#define PCM_MINOR	64		/* of /dev/audio, with major 4 */

/* What the second core takes the samples from, see sound_sample() */
extern struct pcm {
	uint8_t *ring;
	volatile uint32_t rd, wr;	/* bytes since the start: they only grow */
	volatile uint32_t gaps;		/* times that it was empty too early */
	volatile uint16_t half;		/* of the steps of the PWM: silence is in the middle */
	volatile uint8_t on;
	volatile uint8_t run;		/* samples are taken */
	uint8_t hold;			/* turns of the PWM for each sample */
	uint8_t mono;
	volatile uint8_t drain;		/* no more will come: it may get empty */
	uint8_t paused;
	volatile uint8_t waiting;	/* a program, for room or for the end */
	uint32_t rate;
	uint32_t clock;			/* that all this was calculated for */
} pcm;

extern int pcm_open(uint_fast8_t minor, uint16_t flag);
extern int pcm_close(uint_fast8_t minor);
extern int pcm_write(uint_fast8_t minor, uint_fast8_t rawflag, uint_fast8_t flag);
extern int pcm_ioctl(uint_fast8_t minor, uarg_t request, char *data);
extern void pcm_tick(void);

/* In swapper.c */
extern uint8_t *pagemap_borrow(int blocks);
extern void pagemap_return(int blocks);
/* In beep.c */
extern void sound_steps(uint32_t n);
extern void sound_on(void);
#endif
