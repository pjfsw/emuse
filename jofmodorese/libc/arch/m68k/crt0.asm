;____________________________________________________________
;
; Program startup (crt0)
;
; Must be the first object in the link of a program, so that
; _start is at the beginning of the first code hunk: the loader
; starts the program's task there, in user mode, on its own
; user stack.
;
; Calls int main(void), then exits with its return value as the
; exit code, which the parent gets from syswait.
;____________________________________________________________
    section "CODE",code

    xdef _start
    xref _main

SYS_EXIT equ 0                  ; syscall.h

_start:
    jsr _main                   ; The exit code in d0
    move.l d0,d1
    moveq #SYS_EXIT,d0
    trap #0                     ; Does not return
