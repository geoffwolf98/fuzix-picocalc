/*
 * The ways into the kernel and back with memory protection (RP2350), see
 * protect.c. A program runs without rights and has a stack pointer of its own,
 * the PSP. The kernel and all interrupts use the MSP: while a program runs that
 * is at the top of the kernel stack behind its udata, which is empty then.
 *
 * What the processor saves when a program stops stays on the program's stack,
 * and the program goes on with it.
 */
#if PICO_RP2350
#include "kernel-armm0.def"

.syntax unified
.cpu cortex-m33
.thumb
.text

#define KSTACK_TOP	(progbase + UDATA_SIZE_ASM)
#define TO_KERNEL	#6		/* mvn: thread mode, MSP */
#define TO_PROGRAM	#2		/* mvn: thread mode, PSP */
#define MPU_RLAR	0xE000EDA0

/* Out of the interrupt to a piece of the kernel, on the empty kernel stack */
.macro leave_to where
    movs r0, #0
    msr control, r0
    isb
    ldr r0, =(KSTACK_TOP - 8*4)
    mov sp, r0
    ldr r1, =\where
    bic r1, r1, #1              /* a stacked PC has no thumb bit */
    str r1, [r0, #6*4]
    mov r1, #0x01000000         /* thumb bit, no flags */
    str r1, [r0, #7*4]
    mvn lr, TO_KERNEL
    bx lr
.endm

.global isr_svcall
.thumb_func
isr_svcall:
    tst lr, #4
    bne 1f

    /* From the kernel: the program goes on. Its memory may have grown, or it is
       another one. This is the only way back, so it is done here. */
    ldr r0, =KSTACK_TOP
    mov sp, r0
    ldr r1, =progbase
    ldr r1, [r1, #U_DATA__U_PTAB_OFFSET]
    ldr r1, [r1, #P_TAB__P_TOP_OFFSET]
    subs r1, r1, #1
    bic r1, r1, #31
    orr r1, r1, #1
    ldr r2, =MPU_RLAR
    str r1, [r2]
    dsb
    movs r0, #1
    msr control, r0
    isb
    mvn lr, TO_PROGRAM
    bx lr

1:  leave_to system_call

.thumb_func
system_call:
    mrs r0, psp
    bl program_call             /* r0 is the frame to go on with */
.global back_to_program
.thumb_func
back_to_program:
    msr psp, r0
    cpsie i                     /* or the svc is a fault */
    svc #0xff

.global isr_pendsv
.thumb_func
/* The timer asked for this, see preempt.c. It has the lowest priority, so what was
   interrupted is always thread mode. */
isr_pendsv:
    mov r0, sp
    movs r1, #0
    tst lr, #4
    itt ne
    mrsne r0, psp
    movne r1, #1
    push {r4, lr}
    bl preempt_wanted
    pop {r4, lr}
    cbnz r0, 1f
    bx lr
1:  leave_to preempt_program

.thumb_func
preempt_program:
    mrs r0, psp
    push {r0, r1}
    bl preempt_handler          /* reschedule and look for signals */
    pop {r0, r1}
    bl deliver_signal
    b back_to_program

.global isr_hardfault
.thumb_func
/* A fault, also what the memory protection finds. Any stack may be what is wrong */
isr_hardfault:
    mov r3, sp
    mov r0, sp
    tst lr, #4
    it ne
    mrsne r0, psp
    mov r1, lr
    ldr r2, =__StackTop
    mov sp, r2
    push {r3, lr}
    bl fault_in_program         /* keeps r4 to r11 for the report */
    pop {r3, lr}
    cbnz r0, 1f
    mov sp, r3
    b fatal_exception
1:  leave_to fault_handler

.thumb_func
fatal_exception:
    mrs r0, ipsr
    mov r1, sp
    push {r0, r1, r4, r5, r6, r7}
    push {r8, r9, r10, r11}
    mov r0, sp
    ldr r1, =__StackTop
    mov sp, r1
    bl fatal_exception_handler

.global isr_nmi
.thumb_func
/* The other core rang, as this one has not ticked for a while. Even the stack may
   be what is wrong, so take another one. Then go on with whatever it was. */
isr_nmi:
    mov r0, sp
    mov r1, lr
    mov r3, sp
    tst lr, #4
    it ne
    mrsne r0, psp
    ldr r2, =(nmi_stack + 1024)
    mov sp, r2
    push {r3, lr}
    bl sysrq_frozen             /* r0 is the frame */
    pop {r3, lr}
    mov sp, r3
    bx lr

.comm nmi_stack, 1024, 8

/* A signal handler of a program returns to this, as a part of the program: it
   has to be in the flash, which programs can read */
.section .text.signal_return, "ax"
.global signal_return
.thumb_func
signal_return:
    svc #0xfe
#endif
