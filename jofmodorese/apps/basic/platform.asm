;____________________________________________________________
;
; EhBASIC on the new kernel: starting it, reading keys and
; printing, with system calls. All that depends on the system is
; here, and LOAD and SAVE in files.asm. Included first in
; basic.asm, so BASIC_START is where the loader starts the
; program.
;
; System calls: number in d0, arguments in d1, a1 and d2, result
; in d0. They keep all registers except d0, d1, a0 and a1.
;____________________________________________________________

SYS_EXIT    equ 0               ; syscall.h
SYS_READ    equ 2
SYS_WRITE   equ 4
SYS_MALLOC  equ 5
SYS_INPUT_WAITING equ 25
SYS_UPTIME_MILLISECONDS equ 26

STDIN       equ 0
STDOUT      equ 1

;____________________________________________________________
;
; Allocate BASIC's memory and start it. The loader passes argc in
; d0 and argv in a0: the first argument is a program to run.
; LAB_COLD expects the address of the memory in a0 and its size in
; d0. It moves sp into that memory.
;____________________________________________________________
BASIC_START:
    sub.l a2,a2                 ; No script
    cmp.l #2,d0
    blt.s .allocate
    move.l 4(a0),a2             ; argv[1]
.allocate:
    move.l #ram_size,d1
    moveq #SYS_MALLOC,d0
    trap #0
    tst.l d0
    beq.s NO_MEMORY
    move.l d0,a0
    move.w #-1,file_descriptor(a0)  ; No file open, for STOP_LOAD in files.asm
    move.l a2,script_name(a0)
    clr.w exit_code(a0)
    move.l #ram_size,d0
    bra LAB_COLD

;____________________________________________________________
;
; EXIT: back to the shell, with exit code 0. The kernel frees
; BASIC's memory
;____________________________________________________________
LAB_EXIT:
    bne LAB_SNER                ; Something after EXIT
    clr.w exit_code(a3)
    bra END_SCRIPT

NO_MEMORY:
    moveq #STDOUT,d1
    lea .message(pc),a1
    moveq #.message_end-.message,d2
    moveq #SYS_WRITE,d0
    trap #0
    moveq #1,d1                 ; Exit code
    moveq #SYS_EXIT,d0
    trap #0                     ; Does not return

.message:
    dc.b "Not enough memory",10
.message_end:
    even

;____________________________________________________________
;
; Print the character in d0. Keeps all registers.
;____________________________________________________________
VEC_OUT:
    movem.l d0-d2/a0-a1,-(sp)
    moveq #STDOUT,d1
    lea 3(sp),a1                ; The low byte of the saved d0
    moveq #1,d2
    moveq #SYS_WRITE,d0
    trap #0
    movem.l (sp)+,d0-d2/a0-a1
    rts

;____________________________________________________________
;
; Wait for a key. Returns it in d0 with C set, and Z set if it is
; zero. C clear: no key, the program is being killed. Keeps all
; other registers. The kernel reads Enter as 10, BASIC expects 13.
;____________________________________________________________
VEC_IN:
    movem.l d1-d2/a0-a1,-(sp)
    clr.w -(sp)                 ; Room for the character
    moveq #STDIN,d1
    move.l sp,a1
    moveq #1,d2
    moveq #SYS_READ,d0
    trap #0
    move.l d0,d1                ; The number of characters read
    moveq #0,d0
    move.b (sp),d0
    addq.l #2,sp
    subq.l #1,d1
    movem.l (sp)+,d1-d2/a0-a1   ; Does not change the flags
    bne.s .no_key
    cmp.b #10,d0
    bne.s .not_enter
    moveq #13,d0
.not_enter:
    tst.b d0
    ori #1,ccr
    rts
.no_key:
    tst.b d0                    ; Clears C
    rts

;____________________________________________________________
;
; As VEC_IN, but without waiting: C clear if no key is pressed.
; For Ctrl-C in a running program, and GET.
;____________________________________________________________
VEC_POLL:
    movem.l d1/a0-a1,-(sp)
    moveq #STDIN,d1
    moveq #SYS_INPUT_WAITING,d0
    trap #0
    movem.l (sp)+,d1/a0-a1
    tst.l d0                    ; Clears C
    bgt.s VEC_IN                ; There is a key: this does not wait
    rts

;____________________________________________________________
;
; Start RND somewhere new each time BASIC starts: at the time
; since boot, which does not need the clock to be set. Multiplied,
; since times close to each other would give similar numbers.
;____________________________________________________________
SEED_RANDOM:
    moveq #SYS_UPTIME_MILLISECONDS,d0
    trap #0
    mulu #$9E37,d0              ; The low 16 bits, 65 seconds, are enough
    eor.l d0,PRNlword(a3)
    bne.s .done
    addq.l #1,PRNlword(a3)      ; From 0, RND would only give zeros
.done:
    rts
