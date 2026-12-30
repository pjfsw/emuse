;____________________________________________________________
;
; Memory functions of the libc (string.h) that gain much from
; assembly. Called from C: vbcc passes the arguments on the
; stack, 4 bytes each, and expects the result in d0. d0, d1,
; a0 and a1 may be changed.
;____________________________________________________________
    section "CODE",code

    xdef _memset
    xdef _memcpy
    xdef _memmove

;____________________________________________________________
;
; void *memset(void *address, int value, size_t count)
;
; 32 bytes a round, 8 longs without a jump between them, then
; the rest in longs and bytes. Short ones only in bytes: getting
; ready for the longs would take more time than they save.
;____________________________________________________________
_memset:
    move.l 4(sp),a0
    move.l 8(sp),d0
    move.l 12(sp),d1
    cmp.l #16,d1
    blo.s .bytes

    move.l d2,-(sp)
    move.b d0,d2                ; The byte in all four bytes of d0
    lsl.w #8,d0
    move.b d2,d0
    move.w d0,d2
    swap d0
    move.w d2,d0

    move.w a0,d2
    btst #0,d2
    beq.s .even
    move.b d0,(a0)+             ; The 68000 can not write a long to an odd address
    subq.l #1,d1
.even:
    move.l d1,d2
    lsr.l #5,d2
    beq.s .longs
.block:
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    move.l d0,(a0)+
    subq.l #1,d2
    bne.s .block
.longs:
    moveq #31,d2                ; Fewer than 32 bytes left
    and.l d2,d1
    move.w d1,d2
    lsr.w #2,d2
    bra.s .next_long
.long:
    move.l d0,(a0)+
.next_long:
    dbra d2,.long
    moveq #3,d2
    and.l d2,d1
    move.l (sp)+,d2

.bytes:                         ; Fewer than 16 bytes left
    bra.s .next_byte
.byte:
    move.b d0,(a0)+
.next_byte:
    dbra d1,.byte
    move.l 4(sp),d0             ; Returns address
    rts

;____________________________________________________________
;
; The copying for memcpy and memmove, then return to C
;
; Input:  \1 the source, (a1)+ or -(a1)
;         \2 the destination, (a0)+ or -(a0)
;         d1 the number of bytes
;         4(sp) the address to return
;
; 32 bytes a round, then the rest in longs and bytes. If one
; address is even and the other odd, no long can be copied: then
; 8 single bytes a round.
;____________________________________________________________
    macro CopyAndReturn
    cmp.l #16,d1
    blo .last_bytes\@
    move.l d2,-(sp)
    move.w a0,d0
    move.w a1,d2
    eor.w d0,d2
    btst #0,d2
    bne .bytes\@                ; One even, one odd
    btst #0,d0
    beq.s .even\@
    move.b \1,\2                ; Both odd: after one byte both are even
    subq.l #1,d1
.even\@:
    move.l d1,d2
    lsr.l #5,d2
    beq.s .longs\@
.block\@:
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    move.l \1,\2
    subq.l #1,d2
    bne.s .block\@
.longs\@:
    moveq #31,d2                ; Fewer than 32 bytes left
    and.l d2,d1
    move.w d1,d2
    lsr.w #2,d2
    bra.s .next_long\@
.long\@:
    move.l \1,\2
.next_long\@:
    dbra d2,.long\@
    moveq #3,d2
    and.l d2,d1
    move.l (sp)+,d2
    bra.s .last_bytes\@

.bytes\@:
    move.l d1,d2
    lsr.l #3,d2
.byte_block\@:
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    move.b \1,\2
    subq.l #1,d2
    bne.s .byte_block\@
    moveq #7,d2
    and.l d2,d1
    move.l (sp)+,d2

.last_bytes\@:                  ; Fewer than 16 bytes left
    bra.s .next_byte\@
.byte\@:
    move.b \1,\2
.next_byte\@:
    dbra d1,.byte\@
    move.l 4(sp),d0
    rts
    endm

;____________________________________________________________
;
; void *memcpy(void *destination, const void *source, size_t count)
;____________________________________________________________
_memcpy:
    move.l 4(sp),a0
    move.l 8(sp),a1
    move.l 12(sp),d1
copy_forward:
    CopyAndReturn (a1)+,(a0)+

;____________________________________________________________
;
; void *memmove(void *destination, const void *source, size_t count)
;
; As memcpy, but the two may overlap. If destination is inside the
; source, copying from the start would write over bytes that are
; not read yet: then it goes from the end and backwards.
;____________________________________________________________
_memmove:
    move.l 4(sp),a0
    move.l 8(sp),a1
    move.l 12(sp),d1
    move.l a0,d0
    sub.l a1,d0                 ; How far destination is after source...
    cmp.l d1,d0
    bhs copy_forward            ; ...count or more, or before it (a very large number unsigned)
    add.l d1,a0
    add.l d1,a1
    CopyAndReturn -(a1),-(a0)
