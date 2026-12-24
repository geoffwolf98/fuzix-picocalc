/*
 * A PIO state machine and an APS6404 or ESP-PSRAM64H, as in their data sheets:
 * the chip takes what is on the wires when the clock goes up, and shows its
 * data after the clock went down, 6 clocks after the address of a read (0xEB).
 */
#include <stdlib.h>
#include <string.h>
#include "hardware/pio.h"
#include "psram.c"

pio_hw_t pio_hw;
static const uint16_t *program;
static pio_sm_config cfg;
static bool on;
static int pc, delay;
static uint32_t x, y, osr, isr, tx[4], rx[4];
static int osr_left, isr_count, ntx, nrx;
static uint8_t drive, out;		/* the host's four wires */
static bool cs = true, sck;
static uint64_t clocks;			/* of the processor, 150 MHz */

/* The chip */
static uint8_t mem[8 << 20];
static bool present, qpi, reset_ok;
static int count, extra, max_mhz;
static uint32_t shift_in, address;
static uint8_t cmd, chip_out[4];
static bool chip_drive[4];
static uint64_t cs_change, longest, shortest = ~0ull;
static int problems, corrupt;

static void problem(const char *s) { if (problems++ < 5) printf("  %s, clock %d of a transfer\n", s, count); }

static void chip_edge(bool new_cs, bool new_sck)
{
	int i;
	uint8_t in = drive == 15 ? out : rand() & 15;

	/* What it shows comes out up to 2 PIO clocks late */
	for (i = 3; i > 0; i--) { chip_out[i] = chip_out[i-1]; chip_drive[i] = chip_drive[i-1]; }
	if (new_cs != cs) {
		uint64_t t = clocks - cs_change;
		if (new_cs) { if (t > longest) longest = t; }
		else { if (t < shortest) shortest = t; count = 0; shift_in = 0; cmd = 0; }
		if (new_cs) {
			if (!qpi && count == 8) {
				if (cmd == 0x99 && reset_ok) qpi = false;
				reset_ok = cmd == 0x66;
				if (cmd == 0x35) qpi = true;
			}
			if (qpi && count == 2 && cmd == 0xF5) qpi = false;
			chip_drive[0] = false;
		}
		cs_change = clocks;
	}
	if (!new_cs && new_sck && !sck) {		/* up */
		int n = count++;
		if (!qpi) {
			if (n < 8) cmd = cmd << 1 | (in & 1);
		} else if (n < 2)
			cmd = cmd << 4 | in;
		else if (n < 8) {
			address = (address << 4 | in) & 0x7FFFFF;
		} else if (cmd == 0x38) {
			uint32_t a = (address & ~1023) | ((address + (n - 8) / 2) & 1023);
			if (drive != 15) problem("write from nowhere");
			mem[a] = n & 1 ? (mem[a] & 0xF0) | in : (mem[a] & 15) | in << 4;
		}
	}
	if (!new_cs && !new_sck && sck && qpi && cmd == 0xEB && count >= 14) {	/* down */
		uint32_t a = (address & ~1023) | ((address + (count - 14) / 2) & 1023);
		chip_out[0] = (count - 14) & 1 ? mem[a] & 15 : mem[a] >> 4;
		if (150 / 2 / cfg.divider > max_mhz && rand() % 3000 == 0) { chip_out[0] ^= 1 << rand() % 4; corrupt++; }
		chip_drive[0] = true;
	}
}

static uint8_t wires(void)
{
	if (present && chip_drive[extra]) return chip_out[extra];
	return 15;	/* nobody: pulled up */
}

/* One clock of the PIO */
static void clock_pio(void)
{
	uint16_t op;
	int side, arg, next, i;
	bool jump = false, stall = false;
	uint8_t seen = wires();

	clocks += cfg.divider ? cfg.divider : 1;
	if (!on) return;
	if (delay) { delay--; if (present) chip_edge(cs, sck); return; }
	op = program[pc];
	if (pc == psram_offset_patch_wait) op = pio_hw.instr_mem[pc];
	side = op >> 11 & 3;
	arg = op & 255;
	next = pc == cfg.wrap ? cfg.wrap_target : pc + 1;
	if (osr_left == 0 && ntx) {	/* autopull */
		osr = tx[0]; osr_left = 32; ntx--;
		for (i = 0; i < ntx; i++) tx[i] = tx[i+1];
	}
	uint8_t new_out = out, new_drive = drive;
	switch (op >> 13) {
	case 0: {
		int c = arg >> 5; bool go;
		if (c == 0) go = true; else if (c == 2) go = x-- != 0;
		else if (c == 3) go = y == 0; else if (c == 4) go = y-- != 0;
		else { problem("unknown jump"); go = false; }
		if (go) next = arg & 31;
		break; }
	case 2: {
		int n = arg & 31;
		if (arg >> 5) problem("unknown in");
		if (isr_count == 32) {
			if (nrx == 4) { stall = true; break; }
			rx[nrx++] = isr; isr_count = 0; isr = 0;
		}
		isr = isr << n | (seen & 15); isr_count += n;
		if (isr_count == 32 && nrx < 4) { rx[nrx++] = isr; isr_count = 0; isr = 0; }
		break; }
	case 3: {
		int n = arg & 31; uint32_t v;
		if (osr_left < n) { stall = true; break; }
		v = osr >> (32 - n); osr = osr << n; osr_left -= n;
		if (arg >> 5 == 0) new_out = v; else if (arg >> 5 == 1) x = v; else if (arg >> 5 == 2) y = v; else problem("unknown out");
		break; }
	case 5: if (arg != 0x42) problem("unknown mov"); break;
	case 7: if (arg >> 5 == 1) x = arg & 31; else if (arg >> 5 == 4) new_drive = arg & 31; else problem("unknown set"); break;
	default: problem("unknown instruction");
	}
	/* A new clock going up takes what was on the wires until now */
	if (present) chip_edge(side & 1, side >> 1); 
	out = new_out; drive = new_drive;
	cs = side & 1; sck = side >> 1;
	if (present && !cs && drive && chip_drive[0]) problem("both drive the wires");
	if (stall) return;
	delay = op >> 8 & 7;
	pc = next;
}

void put(uint32_t w)
{
	while (ntx == 4) clock_pio();
	tx[ntx++] = w;
	/* The processor takes a while too */
	clock_pio(); clock_pio();
}
uint32_t get(void)
{
	uint32_t w; int i, n = 0;
	while (!nrx) { clock_pio(); if (++n > 100000) { puts("nothing comes"); exit(1); } }
	w = rx[0]; nrx--;
	for (i = 0; i < nrx; i++) rx[i] = rx[i+1];
	return w;
}
void sleep_us(uint32_t us) { uint64_t end = clocks + us * 150ull; while (clocks < end) clock_pio(); }
uint32_t time_us_32(void) { return clocks / 150; }
void sideset(uint bits, bool opt, bool dirs) { if (bits != 2 || opt || dirs) problem("sideset"); }
void pins(int what, uint base, uint n) { if (base != (what == 3 ? 20 : 2)) problem("pins"); }
void shift(int what, bool right, bool automatic, uint bits) { if (right || !automatic || bits != 32) problem("shift"); }
void pio_add_program_at_offset(PIO p, const pio_program_t *g, uint o) { program = g->instructions; }
void pio_sm_init(PIO p, uint sm, uint at, const pio_sm_config *c)
{
	cfg = *c; pc = at; delay = 0; osr_left = isr_count = ntx = nrx = 0; isr = 0;
	/* The SDK leaves the side pins as they are */
}
void pio_sm_set_enabled(PIO p, uint sm, bool o) { on = o; }

static uint32_t buf[2048];
static int one(const char *name, bool chip, bool in_qpi, int late, int fastest, int want_mhz)
{
	uint32_t size, a, b, sum;
	int i, bad = 0;

	printf("%s: ", name);
	present = chip; qpi = in_qpi; extra = late; max_mhz = fastest;
	problems = 0; longest = 0; shortest = ~0ull; cs = true; sck = false; on = false;
	memset(chip_drive, 0, sizeof(chip_drive));
	for (i = 0; i < sizeof(mem); i++) mem[i] = rand();
	size = psram_init(buf);
	if (!chip) return size != 0;
	if (size != 8192 || 75 / cfg.divider != want_mhz) { printf("  wrong size or speed\n"); return 1; }
	for (i = 0; i < 300; i++) {
		int j;
		a = rand() % 2048 * 4096; b = rand() % 2048 * 4096;
		for (j = 0; j < 1024; j++) buf[j] = rand() * 2u;
		sum = psram_write(a, buf);
		if (b != a) psram_write(b, buf + 1024);
		memset(buf + 1024, 0, 4096);
		if (psram_read(a, buf + 1024) != sum || memcmp(buf, buf + 1024, 4096)) bad++;
	}
	printf("  selected at most %d ns, apart at least %d ns, %d blocks wrong, %d problems\n",
		(int)(longest * 20 / 3), (int)(shortest * 20 / 3), bad, problems);
	return bad || problems || longest * 20 / 3 > 8000 || shortest * 20 / 3 < 50;
}

int main(void)
{
	int bad = 0;
	bad += one("after power on", true, false, 0, 100, 37);
	bad += one("after a restart", true, true, 0, 100, 37);
	bad += one("slow to answer", true, false, 1, 100, 37);
	bad += one("very slow to answer", true, false, 2, 100, 37);
	bad += one("errors over 30 MHz", true, true, 0, 30, 25);
	bad += one("errors over 20 MHz", true, false, 0, 20, 18);
	bad += one("always errors", true, false, 0, 0, 0) == 0;
	bad += one("no chip", false, false, 0, 100, 0);
	printf("%d bad\n", bad);
	return bad != 0;
}
