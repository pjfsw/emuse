;____________________________________________________________
;
; Program startup (crt0)
;
; Must be the first object in the link of a program, so that
; _start is at the beginning of the first code hunk: the loader
; starts the program's task there, in user mode, on its own
; user stack.
;
; The loader passes the arguments in a0 (a copy of the command
; line after the program's name) and their length in d0. They
; are kept in program_arguments and program_arguments_length
; (arguments.h). Then int main(void) is called, and its return
; value is the exit code, which the parent gets from syswait.
;____________________________________________________________
    section "CODE",code

    xdef _start
    xdef _program_arguments
    xdef _program_arguments_length
    xref _main

SYS_EXIT equ 0                  ; syscall.h

_start:
    move.l a0,_program_arguments
    move.l d0,_program_arguments_length
    jsr _main                   ; The exit code in d0
    move.l d0,d1
    moveq #SYS_EXIT,d0
    trap #0                     ; Does not return

    section "DATA",data

_program_arguments:
    dc.l 0
_program_arguments_length:
    dc.l 0
