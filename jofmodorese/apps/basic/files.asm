;____________________________________________________________
;
; SAVE "name" and LOAD "name": programs as text files, the same
; text as LIST shows. Both let BASIC do the work: SAVE runs LIST
; with the output going to the file, LOAD lets BASIC read its
; input lines from the file instead of the keyboard. And scripts:
; programs named on the command line.
;____________________________________________________________

SYS_OPEN    equ 10              ; syscall.h
SYS_CLOSE   equ 11

OPEN_READ   equ 0               ; fcntl.h: O_RDONLY
OPEN_WRITE  equ $241            ; O_WRONLY | O_CREAT | O_TRUNC

ENOENT      equ 2               ; errors.h
EBUSY       equ 16
EISDIR      equ 21
ENOSPC      equ 28

LINE_MARGIN equ 1024            ; LOAD needs this much free memory for a line

;____________________________________________________________
;
; SAVE "name". The file is replaced if it exists
;____________________________________________________________
VEC_SV:
    bsr GET_FILE_NAME
    move.l Smeml(a3),a0
    moveq #$3A,d7               ; "No program": do not replace a file with nothing
    tst.l (a0)
    beq LAB_XERR
    move.l #OPEN_WRITE,d2
    bsr OPEN_FILE

    move.b TWidth(a3),-(sp)
    move.b ccflag(a3),-(sp)
    clr.b TWidth(a3)            ; Do not break long lines
    move.b #1,ccflag(a3)        ; Ctrl-C would leave LIST in the middle
    clr.w file_used(a3)
    clr.w file_started(a3)
    clr.l file_error(a3)
    lea SAVE_CHARACTER(pc),a0
    move.l a0,V_OUTPv(a3)
    moveq #0,d0                 ; LIST without line numbers: d0 zero, C clear
    bsr LAB_LIST
    bsr FLUSH_FILE
    move.b (sp)+,ccflag(a3)
    move.b (sp)+,TWidth(a3)

    bsr CLOSE_FILE              ; Also finishes the writing, so it can fail too
    move.l file_error(a3),d1    ; The first error is the one to show
    beq.s .result
    move.l d1,d0
.result:
    tst.l d0
    bmi FILE_ERROR
    rts

;____________________________________________________________
;
; V_OUTP during SAVE: put the character in d0 in the file. LIST
; starts with an empty line and ends lines with 13 and 10, the
; file gets only the 10. Keeps all registers.
;____________________________________________________________
SAVE_CHARACTER:
    movem.l d0/a0,-(sp)
    tst.b d0
    beq.s .done
    cmp.b #13,d0
    beq.s .done
    cmp.b #10,d0
    bne.s .store
    tst.w file_started(a3)
    beq.s .done                 ; The empty line
.store:
    move.w #1,file_started(a3)
    lea file_buffer(a3),a0
    add.w file_used(a3),a0
    move.b d0,(a0)
    addq.w #1,file_used(a3)
    cmp.w #FILE_BUFFER_SIZE,file_used(a3)
    bne.s .done
    bsr FLUSH_FILE
.done:
    movem.l (sp)+,d0/a0
    rts

;____________________________________________________________
;
; Write what is in file_buffer. After an error nothing more is
; written: file_error keeps it for SAVE. Keeps all registers.
;____________________________________________________________
FLUSH_FILE:
    movem.l d0-d2/a0-a1,-(sp)
    moveq #0,d2
    move.w file_used(a3),d2
    beq.s .done
    tst.l file_error(a3)
    bne.s .done
    move.w file_descriptor(a3),d1
    ext.l d1
    lea file_buffer(a3),a1
    moveq #SYS_WRITE,d0
    trap #0
    tst.l d0
    bmi.s .error
    cmp.l d2,d0
    beq.s .done
    moveq #-ENOSPC,d0           ; Not all of it: the disk is full
.error:
    move.l d0,file_error(a3)
.done:
    clr.w file_used(a3)
    movem.l (sp)+,d0-d2/a0-a1
    rts

;____________________________________________________________
;
; LOAD "name". The program in memory is replaced, but not if the
; file can not be opened or read. Does not return: BASIC goes on
; reading lines, now from the file. LOAD_CHARACTER ends that.
;____________________________________________________________
VEC_LD:
    bsr GET_FILE_NAME
LOAD_FILE:                      ; The name is in file_buffer
    move.l #OPEN_READ,d2
    bsr OPEN_FILE
    bsr FILL_BUFFER             ; Before NEW: this fails for a directory
    bsr LAB_1463                ; NEW
    clr.w file_column(a3)
    lea LOAD_CHARACTER(pc),a0
    move.l a0,V_INPTv(a3)
    lea NO_OUTPUT(pc),a0        ; Do not show the lines as they are read
    move.l a0,V_OUTPv(a3)
    bra LAB_127D                ; Wait for a line, without "Ready"

NO_OUTPUT:
    rts

;____________________________________________________________
;
; V_INPT during LOAD: the next character of the file in d0, as
; VEC_IN returns keys. Checks what BASIC does not: that there is
; memory for the line, that it starts with a line number (others
; would be run as commands), and that it is not too long, since
; the end of it would be left out. Keeps all other registers.
;____________________________________________________________
LOAD_CHARACTER:
    movem.l d1/a0,-(sp)
.next:
    move.w file_index(a3),d1
    cmp.w file_used(a3),d1
    bne.s .get
    bsr FILL_BUFFER
    tst.w file_used(a3)
    beq.s .end_of_file
    moveq #0,d1
.get:
    lea file_buffer(a3),a0
    moveq #0,d0
    move.b (a0,d1.w),d0
    addq.w #1,file_index(a3)
    cmp.b #13,d0                ; Files from other systems can have 13 and 10
    beq.s .next
    cmp.b #10,d0
    beq.s .end_of_line

    tst.w file_column(a3)
    bne.s .in_line
    cmp.b #' ',d0
    beq.s .next
    cmp.b #9,d0
    beq.s .next
    moveq #$0C,d7               ; "Out of memory"
    move.l Ememl(a3),d1
    sub.l Sfncl(a3),d1
    cmp.l #LINE_MARGIN,d1
    blt LAB_XERR
    moveq #$02,d7               ; "Syntax"
    cmp.b #'0',d0
    bcs LAB_XERR
    cmp.b #'9',d0
    bhi LAB_XERR
.in_line:
    addq.w #1,file_column(a3)
    moveq #$38,d7               ; "Line too long"
    cmp.w #Ibuffe-Ibuffs-1,file_column(a3)
    bhi LAB_XERR
    bra.s .return

.end_of_file:
    tst.w file_column(a3)
    beq.s .finished
.end_of_line:                   ; Also when the last line does not end with 10
    clr.w file_column(a3)
    moveq #13,d0
.return:
    movem.l (sp)+,d1/a0
    tst.b d0
    ori #1,ccr                  ; C: there is a character
    rts

.finished:
    bsr CLOSE_FILE
    bsr LAB_1491                ; Flush the stack: this does not return to BASIC's input
    tst.l script_name(a3)
    beq LAB_1274                ; "Ready"
    moveq #0,d0                 ; Script: RUN without a line number, Z set
    bra LAB_RUN

;____________________________________________________________
;
; "basic name" in the shell: load the program and run it, then go
; back to the shell instead of to "Ready". The exit code is 1
; after an error or Ctrl-C.
;____________________________________________________________
RUN_SCRIPT:
    move.l #-1,Clinel(a3)       ; Not in a line, for the error messages
    move.l script_name(a3),a0
    lea file_buffer(a3),a1
    move.w #FILE_BUFFER_SIZE-2,d0
.copy:
    move.b (a0)+,(a1)+
    dbeq d0,.copy
    clr.b (a1)                  ; If it was too long: then it is not found
    bra LOAD_FILE

END_SCRIPT:
    tst.b TPos(a3)
    beq.s .exit
    bsr LAB_CRLF                ; The shell's prompt on a line of its own
.exit:
    moveq #0,d1
    move.w exit_code(a3),d1
    moveq #SYS_EXIT,d0
    trap #0                     ; Does not return

;____________________________________________________________
;
; Called first for every BASIC error (LAB_XERR). During LOAD, go
; back to the keyboard and screen, and remove the program: with
; only a part of it in memory, SAVE could destroy the file.
; Keeps d7.
;____________________________________________________________
STOP_LOAD:
    tst.w file_descriptor(a3)
    bmi.s .done
    bsr CLOSE_FILE
    move.l (sp)+,a2             ; NEW flushes the stack, all but its own return address
    bsr LAB_1463
    jmp (a2)
.done:
    rts

;____________________________________________________________
;
; Evaluate the string after SAVE or LOAD, and copy it to
; file_buffer with a zero after it
;____________________________________________________________
GET_FILE_NAME:
    bsr LAB_GBYT
    beq LAB_SNER                ; No name
    bsr LAB_EVEX
    tst.b Dtypef(a3)
    bpl LAB_TMER                ; A number
    bsr LAB_22B6                ; d0 = length, a0 = the string
    moveq #$30,d7               ; "File not found"
    tst.l d0
    beq LAB_XERR
    cmp.l #FILE_BUFFER_SIZE,d0
    bcc LAB_XERR
    lea file_buffer(a3),a1
.copy:
    move.b (a0)+,(a1)+
    subq.l #1,d0
    bne.s .copy
    clr.b (a1)
    bsr LAB_GBYT
    bne LAB_SNER                ; Something after the name
    rts

;____________________________________________________________
;
; Open the file named in file_buffer, with the flags in d2
;____________________________________________________________
OPEN_FILE:
    lea file_buffer(a3),a0
    move.l a0,d1
    moveq #SYS_OPEN,d0
    trap #0
    tst.l d0
    bmi.s FILE_ERROR
    move.w d0,file_descriptor(a3)
    rts

;____________________________________________________________
;
; Read the next part of the file into file_buffer. file_used is
; the number of characters, 0 at the end of the file. Keeps all
; registers.
;____________________________________________________________
FILL_BUFFER:
    movem.l d0-d2/a0-a1,-(sp)
    move.w file_descriptor(a3),d1
    ext.l d1
    lea file_buffer(a3),a1
    move.l #FILE_BUFFER_SIZE,d2
    moveq #SYS_READ,d0
    trap #0
    tst.l d0
    bmi.s .error
    move.w d0,file_used(a3)
    clr.w file_index(a3)
    movem.l (sp)+,d0-d2/a0-a1
    rts
.error:
    lea LOAD_CHARACTER(pc),a0
    cmp.l V_INPTv(a3),a0
    beq.s FILE_ERROR            ; In the middle of LOAD: STOP_LOAD closes the file
    move.l d0,d2
    bsr CLOSE_FILE              ; Nothing loaded yet: keep the program
    move.l d2,d0

;____________________________________________________________
;
; BASIC error for the negative error code in d0
;____________________________________________________________
FILE_ERROR:
    moveq #$30,d7               ; "File not found"
    cmp.l #-ENOENT,d0
    beq LAB_XERR
    moveq #$32,d7               ; "File in use"
    cmp.l #-EBUSY,d0
    beq LAB_XERR
    moveq #$34,d7               ; "Disk full"
    cmp.l #-ENOSPC,d0
    beq LAB_XERR
    moveq #$36,d7               ; "Is a directory"
    cmp.l #-EISDIR,d0
    beq LAB_XERR
    moveq #$3C,d7               ; "File", for all others
    bra LAB_XERR

;____________________________________________________________
;
; Close the file, and go back to the keyboard and screen. Returns
; 0 or a negative error code in d0
;____________________________________________________________
CLOSE_FILE:
    lea VEC_IN(pc),a0
    move.l a0,V_INPTv(a3)
    lea VEC_OUT(pc),a0
    move.l a0,V_OUTPv(a3)
    clr.b TPos(a3)              ; The screen's cursor is at the start of a line
    move.w file_descriptor(a3),d1
    ext.l d1
    move.w #-1,file_descriptor(a3)
    moveq #SYS_CLOSE,d0
    trap #0
    rts
