;____________________________________________________________
;
; 32-bit division helpers called by vbcc generated code. The
; 68000 only has a 32/16-bit divide (divu.w/divs.w), so C's
; 32-bit / and % on long and int end up here.
;
; In:  d0 = dividend, d1 = divisor
; Out: d0 = quotient, d1 = remainder (% uses d1)
; Only d0/d1 are changed. Division by zero raises the CPU's
; zero divide exception (from the divu.w below).
;____________________________________________________________
    section "CODE",code

    xdef __divu
    xdef __divs

;____________________________________________________________
;
; Unsigned 32-bit division
;____________________________________________________________
__divu:
    move.l d2,-(sp)
    move.l d1,d2
    swap d2
    tst.w d2
    bne.s .large                ; Divisor >= 65536

    ; Divisor < 65536: two divu.w, high word first. The
    ; remainder of each step is < divisor, so the next
    ; step's quotient always fits in 16 bits.
    move.l d0,d2
    clr.w d0
    swap d0                     ; d0 = high word of dividend
    divu.w d1,d0                ; d0 = remainder:quotient high (traps on zero)
    swap d2
    move.w d0,d2                ; d2 = low word of dividend:quotient high
    swap d2                     ; d2 = quotient high:low word of dividend
    move.w d2,d0                ; d0 = remainder:low word of dividend
    divu.w d1,d0                ; d0 = remainder:quotient low
    move.w d0,d2                ; d2 = quotient
    clr.w d0
    swap d0
    move.l d0,d1                ; d1 = remainder
    move.l d2,d0                ; d0 = quotient
    move.l (sp)+,d2
    rts

.large:
    ; Divisor >= 65536: shift and subtract, one quotient bit
    ; per round. The dividend is shifted out of d0 at the top
    ; while the quotient bits are shifted in at the bottom.
    move.l d3,-(sp)
    moveq #0,d2                 ; Remainder
    moveq #31,d3
.loop:
    add.l d0,d0                 ; Top bit of dividend into X
    addx.l d2,d2                ; ...and into the remainder
    bcs.s .subtract             ; Remainder passed 32 bits: surely >= divisor
    cmp.l d1,d2
    blo.s .next
.subtract:
    sub.l d1,d2
    addq.l #1,d0                ; Quotient bit
.next:
    dbra d3,.loop
    move.l d2,d1                ; d1 = remainder, d0 = quotient
    move.l (sp)+,d3
    move.l (sp)+,d2
    rts

;____________________________________________________________
;
; Signed 32-bit division, rounded toward zero as in C: the
; quotient is negative if the signs differ, the remainder has
; the sign of the dividend.
;____________________________________________________________
__divs:
    move.l d2,-(sp)
    moveq #0,d2                 ; Bit 0: negate quotient, bit 1: negate remainder
    tst.l d0
    bpl.s .dividend_positive
    neg.l d0
    moveq #3,d2
.dividend_positive:
    tst.l d1
    bpl.s .divisor_positive
    neg.l d1
    eori.b #1,d2
.divisor_positive:
    bsr __divu                  ; Keeps d2
    btst #0,d2
    beq.s .quotient_done
    neg.l d0
.quotient_done:
    btst #1,d2
    beq.s .remainder_done
    neg.l d1
.remainder_done:
    move.l (sp)+,d2
    rts
