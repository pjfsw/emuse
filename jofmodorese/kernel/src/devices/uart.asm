;____________________________________________________________
;
; UART driver (16C550), level 5 interrupt
;
; Receive: every character goes to the serial console
; (console_input). Transmit: a 256 byte ring buffer, sent from
; the transmitter empty (THRE) interrupt, up to 16 bytes (the
; FIFO size) per interrupt. Flow control: RTS, switched by the
; console layer through serial.c.
;
; The BIOS has set up the UART (speed, FIFO).
;____________________________________________________________
    include "hardware.i"

    section "CODE",code

    xdef _uart_init
    xdef _uart_isr
    xdef _uart_tx_write
    xdef _uart_rts_on
    xdef _uart_rts_off
    xref _console_input
    xref _serial_console
    xref _serial_tx_space
    xref _scheduler_interrupt_exit

LSR_DR          equ 0           ; LSR bit: received data available
IER_ETBEI_BIT   equ 1           ; IER bit: THRE interrupt enabled
MCR_RTS_BIT     equ 1           ; MCR bit: RTS, the sender may transmit
IIR_NONE_BIT    equ 0           ; IIR bit: set when no interrupt is pending
IIR_ID_MASK     equ $0e
IIR_THRE        equ $02         ; IIR id: transmitter empty
TX_FIFO_SIZE    equ 16

;____________________________________________________________
;
; void uart_init(void)
;
; Empty transmit buffer, receive interrupt on, RTS on.
;____________________________________________________________
_uart_init:
    clr.b tx_rd
    clr.b tx_wr
    move.b #IER_ERBI,UART_BASE+UART_IER ; THRE interrupt only when there is data
    bset.b #MCR_RTS_BIT,UART_BASE+UART_MCR
    rts

;____________________________________________________________
;
; int uart_tx_write(REG("a1") const char *buffer, REG("d0") int length)
;
; Copy as much of the buffer as fits into the transmit buffer and
; start sending. Returns the number of bytes copied, 0 if the
; transmit buffer is full. Call with interrupts disabled.
;____________________________________________________________
_uart_tx_write:
    move.l d2,-(sp)
    moveq #0,d1
    move.b tx_wr,d1             ; d1 = next free position
    moveq #0,d2
    move.b tx_rd,d2
    sub.b d1,d2
    subq.b #1,d2                ; d2 = free bytes: one slot always stays empty
    cmp.l d0,d2
    bls.s .count                ; Fewer free than wanted: copy what fits
    move.l d0,d2
.count:
    move.l d2,d0                ; The result
    beq.s .done
    lea tx_buf,a0
    subq.w #1,d2
.copy:
    move.b (a1)+,(a0,d1.w)
    addq.b #1,d1                ; Byte: wraps at 256 by itself
    dbra d2,.copy
    move.b d1,tx_wr
    btst.b #IER_ETBEI_BIT,UART_BASE+UART_IER
    bne.s .done
    bset.b #IER_ETBEI_BIT,UART_BASE+UART_IER ; Interrupts at once if the FIFO is empty
.done:
    move.l (sp)+,d2
    rts

;____________________________________________________________
;
; void uart_rts_on(CharDevice *device)
;
; Let the sender transmit
;____________________________________________________________
_uart_rts_on:
    bset.b #MCR_RTS_BIT,UART_BASE+UART_MCR
    rts

;____________________________________________________________
;
; void uart_rts_off(CharDevice *device)
;
; Ask the sender to stop transmission
;____________________________________________________________
_uart_rts_off:
    bclr.b #MCR_RTS_BIT,UART_BASE+UART_MCR
    rts

;____________________________________________________________
;
; Interrupt handler, until IIR says nothing is pending
;____________________________________________________________
_uart_isr:
    movem.l d0-d2/a0-a1,-(sp)   ; d0-d1/a0-a1: scratch registers of C functions
.next:
    move.b UART_BASE+UART_IIR,d0 ; Reading it clears a THRE interrupt
    btst #IIR_NONE_BIT,d0
    bne.s .done
    and.b #IIR_ID_MASK,d0
    cmp.b #IIR_THRE,d0
    beq.s .transmit

.receive:                       ; Received data or timeout
    btst.b #LSR_DR,UART_BASE+UART_LSR
    beq.s .next
    moveq #0,d0
    move.b UART_BASE+UART_RBR,d0
    lea _serial_console,a0
    jsr _console_input          ; Console in a0, character in d0
    bra.s .receive

.transmit:                      ; FIFO empty: refill it from the buffer
    lea tx_buf,a0
    moveq #0,d2
    move.b tx_rd,d2
    moveq #TX_FIFO_SIZE-1,d1
.fill:
    cmp.b tx_wr,d2
    beq.s .empty
    move.b (a0,d2.w),UART_BASE+UART_THR
    addq.b #1,d2                ; Byte: wraps at 256 by itself
    dbra d1,.fill
    move.b d2,tx_rd
    bra.s .space
.empty:
    move.b d2,tx_rd
    bclr.b #IER_ETBEI_BIT,UART_BASE+UART_IER ; Nothing left: THRE interrupt off
.space:
    jsr _serial_tx_space        ; Room in the buffer: wake a waiting writer
    bra.s .next

.done:
    movem.l (sp)+,d0-d2/a0-a1
    jmp _scheduler_interrupt_exit ; rte, or a switch to a task woken here

    section "BSS",bss

tx_buf: ds.b 256
tx_rd:  ds.b 1                  ; Next byte to send
tx_wr:  ds.b 1                  ; Next free position, tx_rd == tx_wr: empty
