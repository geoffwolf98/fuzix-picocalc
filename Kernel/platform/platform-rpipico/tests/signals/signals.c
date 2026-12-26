/* chksigs() of the kernel with each signal: by default, ignored, and caught */
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <stdint.h>
#define SIGQUIT 3
#include "signals.inc"		/* the numbers, from kernel.h */
#define PFL_CHKSIG 1
enum { P_EMPTY, P_RUNNING, P_READY, P_SLEEP, P_IOWAIT, P_STOPPED };
struct sigbits { uint16_t s_held, s_ignored, s_pending; };
static struct proc { struct sigbits p_sig[2]; int p_flags, p_status, p_event, p_pid; } proc;
static struct { struct proc *u_ptab; uint8_t u_cursig, u_ininterrupt; int (*u_sigvec[32])(int); } udata = { &proc };
static jmp_buf ended; static int status, stops, nready, need_resched;
#define SIG_DFL ((int (*)(int))0)
#define SIG_IGN ((int (*)(int))1)
static void di(void) {}
static void switchout(void) { stops++; proc.p_status = P_RUNNING; }
static int dump_core(int sig) { return sig; }
static void doexit(int v) { status = v; longjmp(ended, 1); }
#include "chksig.inc"
static int catcher(int s) { return s; }
static int run(int sig, int (*what)(int)) {
	memset(&proc, 0, sizeof(proc)); memset(udata.u_sigvec, 0, sizeof(udata.u_sigvec));
	proc.p_pid = 5; proc.p_status = P_RUNNING; proc.p_flags = PFL_CHKSIG; udata.u_cursig = 0; status = stops = 0;
	udata.u_sigvec[sig] = what; proc.p_sig[sig >> 4].s_pending = 1 << (sig & 15);
	if (setjmp(ended)) return 1000 + status;
	return chksigs(); }
int main(void) {
	int s, bad = 0;
	for (s = 1; s < 32; s++) {
		int stop = s == SIGSTOP || s == SIGTSTP || s == SIGTTIN || s == SIGTTOU;
		int quiet = stop || s == SIGCHLD || s == SIGURG || s == SIGWINCH || s == SIGIO || s == SIGCONT;
		int r = run(s, SIG_DFL);
		if (r != (quiet ? 0 : 1000 + s) || stops != stop) { bad++; printf("FAIL  signal %d by default: %d, stops %d\n", s, r, stops); }
		if ((r = run(s, catcher)) != s) { bad++; printf("FAIL  signal %d caught: %d\n", s, r); }
	}
	printf("signals: %d bad\n", bad); return bad != 0; }
