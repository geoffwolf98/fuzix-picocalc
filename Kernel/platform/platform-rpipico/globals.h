#ifndef GLOBALS_H
#define GLOBALS_H

#define FLASH_OFFSET (96*1024)

extern void flash_dev_init(void);
extern void sd_rawinit(void);

extern void contextswitch(ptptr p);
extern void pagemap_more(void);	/* only once: see PICOIOC_WIFI_GIVE */

struct svc_frame
{
	uint32_t r12;
	uint32_t pc;
	uint32_t lr;
	uint32_t r0;
	uint32_t r1;
	uint32_t r2;
	uint32_t r3;
};

struct exception_frame
{
	uint32_t r0;
	uint32_t r1;
	uint32_t r2;
	uint32_t r3;
	uint32_t r12;
	uint32_t lr;
	uint32_t pc;
	uint32_t psr;
};

struct extended_exception_frame
{
	uint32_t r8;
	uint32_t r9;
	uint32_t r10;
	uint32_t r11;
	uint32_t cause;
	uint32_t sp;
	uint32_t r4;
	uint32_t r5;
	uint32_t r6;
	uint32_t r7;
	uint32_t r0;
	uint32_t r1;
	uint32_t r2;
	uint32_t r3;
	uint32_t r12;
	uint32_t lr;
	uint32_t pc;
	uint32_t psr;
};

extern void psram_swap_init(void);

/* protect.c */
extern void protect_init(void);

/* flashprog.c */
#ifdef CONFIG_FLASH_PROGRAMS
struct flash_prog;
extern void flashprog_init(void);
extern usize_t flashprog_room(uaddr_t a);
extern uaddr_t flashprog_in_file(uaddr_t a);
extern const struct flash_prog *flashprog_find(const uint8_t *ident);
extern void flashprog_started(const struct flash_prog *p);
extern void flashprog_missed(const uint8_t *ident, const char *name);
extern int flashprog_line(char *data);
extern int flashprog_fast(char *data);
#endif

#endif

