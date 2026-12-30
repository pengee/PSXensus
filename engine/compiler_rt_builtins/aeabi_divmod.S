@ aeabi_divmod.S - PSXensus-authored, in the ihu/divide.s house style.
@
@ lightning's integer div/mod emitters bake calls to the GCC AEABI names, which unlike the
@ Windows ARM __rt_* pair return quotient AND remainder: r0 = a / b, r1 = a % b. Two live
@ registers out of a call are not expressible in plain C here, so this is hand-assembled.
@ Restoring long division, 32 rounds, nothing above the A9 baseline the fleet gate keeps.
@ b == 0 is undefined in the AEABI; we terminate with quotient 0xFFFFFFFF and remainder a.
    .syntax unified
    .thumb
    .text

    .globl __aeabi_uidivmod
    .p2align 2
    .thumb_func
__aeabi_uidivmod:               @ r0 = a, r1 = b
    push    {r4, r5, lr}        @ r4/r5 are callee-saved: lightning's code calls this one directly
    movs    r4, #0              @ quotient
    movs    r5, #0              @ remainder
    movs    r2, #32             @ rounds
1:  lsls    r0, r0, #1          @ the dividend's next bit leaves through carry...
    adcs    r5, r5, r5          @ ...and arrives at the remainder's bottom
    lsls    r4, r4, #1          @ make room for this quotient bit
    cmp     r5, r1
    blo     2f
    subs    r5, r1              @ remainder >= divisor: subtract it
    orrs    r4, r4, #1          @ and set the bit
2:  subs    r2, r2, #1
    bne     1b
    mov     r0, r4
    mov     r1, r5
    pop     {r4, r5, pc}

    .globl __aeabi_idivmod
    .p2align 2
    .thumb_func
__aeabi_idivmod:                @ r0 = a, r1 = b, C truncation toward zero
    push    {r4, r5, lr}
    mov     r4, r0              @ keep the originals: a = r4, b = r5
    mov     r5, r1
    eors    r3, r0, r1          @ quotient is negative when the signs differ
    it      mi
    rsbmi   r0, r0, #0          @ |a| (INT_MIN stays INT_MIN; the wrap is the AEABI answer)
    cmp     r1, #0
    it      mi
    rsbmi   r1, r1, #0          @ |b|
    bl      __aeabi_uidivmod    @ r0 = |a| / |b|, r1 = |a| % |b|
    cmp     r3, #0
    it      mi
    rsbmi   r0, r0, #0          @ quotient sign
    mov     r2, r0              @ (Thumb MULS wants dst == first source: q into r2...)
    muls    r2, r5              @ ...times b)
    rsbs    r1, r2, r4          @ (carries a's sign automatically, no masking needed)
    pop     {r4, r5, pc}
