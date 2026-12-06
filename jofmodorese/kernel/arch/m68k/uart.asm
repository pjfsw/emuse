;____________________________________________________________
;
; UART receive interrupt, level 5
;
; Replaces the BIOS handler: every received character is
; given to the dispatcher. The BIOS has set up the UART
; (speed, FIFO, receive interrupt).
;____________________________________________________________
    include "hardware.i"

    section "CODE",code

    xdef _uart_isr
    xref _dispatch_input

LSR_DR equ 0                    ; LSR bit: received data available

_uart_isr:
    movem.l d0-d1/a0-a1,-(sp)   ; Scratch registers of the C function
.next:
    btst.b #LSR_DR,UART_BASE+UART_LSR
    beq.s .done
    moveq #0,d0
    move.b UART_BASE+UART_RBR,d0
    jsr _dispatch_input         ; Character in d0
    bra.s .next
.done:
    movem.l (sp)+,d0-d1/a0-a1
    rte
