#ifndef DCP_H
#define DCP_H

/*
 * The double coprocessor of the RP2350, which programs may use (see
 * Library/libs/dcp_armm0.S). A program can be stopped in the middle of a calculation, by
 * the timer or for a signal. Whenever the kernel takes over it puts that aside, on the
 * kernel stack of the program, and brings it back before the program goes on. So there
 * is never one under way while the kernel runs or another program is made ready.
 *
 * The order and the instructions are those of double_aeabi_dcp.S in the Pico SDK: PCMP,
 * PXMD, PYMD, REFD, WXMD, WYMD, WEFD. But REFD does not end the calculation, as tried on
 * the device: the coprocessor stayed busy, for all programs, and each calculation then
 * put that aside. To read a result (RDDM) ends it.
 */
#if PICO_RP2350 && defined(CONFIG_PROTECT)
struct dcp {
	int32_t busy;		/* below 0: there is something in state[] */
	uint32_t state[6];
};

static inline __attribute__((always_inline)) void dcp_aside(struct dcp *d)
{
	uint32_t *s = d->state;
	uint32_t a, b;

	asm volatile("mrc2 p4, #0, %0, c0, c0, #1" : "=r"(d->busy));
	if (d->busy >= 0)
		return;
	asm volatile("mrrc2 p4, #0, %0, %1, c8" : "=r"(s[0]), "=r"(s[1]));
	asm volatile("mrrc2 p4, #0, %0, %1, c9" : "=r"(s[2]), "=r"(s[3]));
	asm volatile("mrrc p4, #0, %0, %1, c10" : "=r"(s[4]), "=r"(s[5]));
	asm volatile("mrrc p4, #5, %0, %1, c0" : "=r"(a), "=r"(b));
}

static inline __attribute__((always_inline)) void dcp_back(struct dcp *d)
{
	uint32_t *s = d->state;

	if (d->busy >= 0)
		return;
	asm volatile("mcrr p4, #0, %0, %1, c0" :: "r"(s[0]), "r"(s[1]));
	asm volatile("mcrr p4, #0, %0, %1, c1" :: "r"(s[2]), "r"(s[3]));
	asm volatile("mcrr p4, #0, %0, %1, c2" :: "r"(s[4]), "r"(s[5]));
}
#else
struct dcp {
	int32_t busy;
};
#define dcp_aside(d) ((void)(d))
#define dcp_back(d) ((void)(d))
#endif

#endif
