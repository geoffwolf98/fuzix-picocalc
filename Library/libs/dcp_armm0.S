/*
 * Calculating with doubles on the double coprocessor of the RP2350. The names are those
 * that the compiler calls, so programs do not have to know.
 *
 * The steps of each calculation are from the Raspberry Pi Pico SDK
 * (double_aeabi_dcp.S and dcp_canned.inc.S):
 * Copyright (c) 2020-2024 Raspberry Pi (Trading) Ltd.
 * SPDX-License-Identifier: BSD-3-Clause. See dcp_armm0.inc
 *
 * The coprocessor takes numbers below 2^-1022 for 0. What could have to do with those
 * goes to the routines of GCC, which are here as __soft_... (see Makefile.armm0), so
 * that all results are as exact as without it. A few are better: GCC's difference of two
 * numbers, one 2^33 times the other, can be one off in the last place.
 *
 * It holds numbers between two steps. The kernel keeps them when it stops a program
 * there. A signal handler can come there as well: each function looks if one is under
 * way, and then puts it back at the end.
 */
#if defined(__ARM_ARCH_8M_MAIN__)
#include "dcp_armm0.inc"

.syntax unified
.thumb
.text

.macro function name
.section .text.dcp.\name, "ax"
.p2align 2
.global \name
.type \name, %function
.thumb_func
\name:
.endm

/* If a calculation is under way: this one with the other put aside */
.macro begin
	.inst.w	0xfe10f430		/* PCMP apsr_nzcv, which some assemblers refuse */
	bmi	8f
.endm
.macro under_way
8:	push	{r4, lr}
	bl	__dcp_aside
	bl	9f
	b	__dcp_back
9:
.endm

.section .text.dcp.aside, "ax"
.thumb_func
__dcp_aside:			/* leaves r0 to r3 alone, 24 bytes on the stack */
	sub	sp, #24
	push	{r0, r1}
	PXMD	r0, r1
	strd	r0, r1, [sp, #8]
	PYMD	r0, r1
	strd	r0, r1, [sp, #16]
	REFD	r0, r1
	strd	r0, r1, [sp, #24]
	RDDM	r0, r1			/* only this ends it: REFD does not */
	pop	{r0, r1}
	bx	lr
.thumb_func
__dcp_back:			/* keeps the result, in r0 and r1 */
	pop	{r2, r3}
	WXMD	r2, r3
	pop	{r2, r3}
	WYMD	r2, r3
	pop	{r2, r3}
	WEFD	r2, r3
	pop	{r4, pc}

/* Add and subtract: one of them is at least 2^-959, so there is nothing too small */
.macro sum name
function \name
	orr	r12, r1, r3
	tst	r12, #0x7c000000
	beq	7f
	begin
.endm
.macro sum_end soft
	bx	lr
7:	b.w	\soft
.endm

sum __aeabi_dadd
1:	dcp_dadd_m r0,r1,r0,r1,r2,r3
	sum_end __soft_dadd
	under_way
	b	1b

sum __aeabi_dsub
1:	dcp_dsub_m r0,r1,r0,r1,r2,r3
	sum_end __soft_dsub
	under_way
	b	1b

sum __aeabi_drsub
1:	dcp_dsub_m r0,r1,r2,r3,r0,r1
	sum_end __soft_drsub
	under_way
	b	1b

/* Both are at least 2^-511, so the product is not too small */
function __aeabi_dmul
	tst	r1, #0x60000000
	it	ne
	tstne	r3, #0x60000000
	beq	7f
	begin
1:	push	{r4, lr}
	dcp_dmul_m r0,r1,r0,r1,r2,r3,r0,r1,r2,r3,r4,r12,r14
	pop	{r4, pc}
7:	b.w	__soft_dmul
	under_way
	b	1b

/* Here the result says it: 0, infinite or no number is done again */
function __aeabi_ddiv
	push	{r0, r1, r2, r3, r4, lr}
	begin
	bl	1f
2:	ubfx	r2, r1, #20, #11
	subs	r2, #1
	movw	r3, #2046
	cmp	r2, r3
	bhs	7f
	add	sp, #16
	pop	{r4, pc}
7:	pop	{r0, r1, r2, r3, r4, lr}
	b.w	__soft_ddiv
8:	adr	r4, 2b
	adds	r4, #1
	push	{r3, r4}		/* where __dcp_back goes on */
	bl	__dcp_aside
	bl	1f
	b	__dcp_back
1:	dcp_ddiv_m r0,r1,r0,r1,r2,r3,r0,r1,r2,r3,r12
	bx	lr

/* For sqrt(), which sees to it that x is not too small, and above 0 */
function __dcp_sqrt
	begin
1:	dcp_dsqrt_m r0,r1,r0,r1,r0,r1,r2,r3,r12
	bx	lr
	under_way
	b	1b

function __aeabi_i2d
	begin
1:	dcp_int2double_m r0,r1,r0
	bx	lr
	under_way
	b	1b

function __aeabi_ui2d
	begin
1:	dcp_uint2double_m r0,r1,r0
	bx	lr
	under_way
	b	1b

/* Comparing. One of them is at least 2^-959 */
.macro compare name soft a b c d yes no
function \name
	orr	r12, r1, r3
	tst	r12, #0x7c000000
	beq	7f
	begin
1:	dcp_dcmp_m apsr_nzcv,\a,\b,\c,\d
	ite	\yes
	mov\yes	r0, #1
	mov\no	r0, #0
	bx	lr
7:	b.w	\soft
	under_way
	b	1b
.endm

compare __aeabi_dcmpeq __soft_dcmpeq r0 r1 r2 r3 eq ne
compare __aeabi_dcmplt __soft_dcmplt r2 r3 r0 r1 hi ls
compare __aeabi_dcmple __soft_dcmple r2 r3 r0 r1 hs lo
compare __aeabi_dcmpge __soft_dcmpge r0 r1 r2 r3 hs lo
compare __aeabi_dcmpgt __soft_dcmpgt r0 r1 r2 r3 hi ls
#endif
