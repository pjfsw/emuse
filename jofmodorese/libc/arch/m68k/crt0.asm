;____________________________________________________________
;
; Program startup (crt0)
;
; Must be the first object in the link of a program, so that
; _start is at the beginning of the first code hunk: the loader
; starts the program's task there, in user mode, on its own
; user stack.
;
; The loader passes the words of the command line as execve
; does: d0 = argc, a0 = argv (argv[0] the name as typed,
; argv[argc] NULL). They become the arguments of
; int main(int argc, char *argv[]), and main's return value
; the exit code, which the parent gets from syswait.
;____________________________________________________________
    section "CODE",code

    xdef _start
    xref _main

SYS_EXIT equ 0                  ; syscall.h

_start:
    move.l a0,-(sp)             ; argv: vbcc passes arguments on the stack,
    move.l d0,-(sp)             ; argc   the first one at the lowest address
    jsr _main                   ; The exit code in d0
    move.l d0,d1
    moveq #SYS_EXIT,d0
    trap #0                     ; Does not return
