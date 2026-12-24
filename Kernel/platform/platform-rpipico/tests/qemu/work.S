/* A sum that needs every register, the flags, and ldm/stm to survive */
.syntax unified
.thumb
.text
.global work, work_end
.thumb_func
work:
    push {r4-r11, lr}
    mov r12, r2
    mov r4, r0
    movs r5, #17
    movs r6, #33
    movs r7, #65
    mov r8, r0
    mov r9, r5
    mov r10, r6
    mov r11, r7
1:  adds r4, r4, r5
    adcs r5, r6
    adcs r6, r7
    adcs r7, r4
    adc r8, r8, r7
    adds r9, r9, r8
    adc r10, r10, r9
    adc r11, r11, r10
    stm r1, {r4-r11}
    movs r4, #0
    mov r8, r4
    ldm r1, {r4-r11}
    push {r4-r7, lr}
    movs r4, #0
    pop {r4-r7, lr}
    adds r0, r0, r4
    ite cs
    addcs r0, r0, r11
    eorcc r0, r0, r10
    mov lr, r0
    adds r0, lr, r9
    subs r12, r12, #1
    bne 1b
    pop {r4-r11, pc}
.align 2
work_end:

/* Wait for both words at r0 to be set */
.global spin
.thumb_func
spin:
    ldrd r1, r2, [r0]
    cmp r1, #0
    beq spin
    cmp r2, #0
    beq spin
    bx lr
