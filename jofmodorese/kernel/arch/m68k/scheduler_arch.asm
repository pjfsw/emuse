;____________________________________________________________
;
; Task context switching
;
; All saving, switching and restoring of task contexts is done
; here. A task that is not running has its context on its own
; stack, in the same layout as an interrupt leaves it:
;
;   ssp ->  d0-d7/a0-a6   (15 longwords)
;           SR            (word)
;           PC            (longword)
;
; Task.ssp (offset 0) holds the saved stack pointer and
; Task.usp (offset 4) the saved user stack pointer. The first
; context of a new task is built by schedule_task (scheduler.c).
;
; The context is saved by three kinds of entry, which can be mixed
; freely since they leave the same layout:
;   task_yield                voluntary, called by the task
;   scheduler_isr             involuntary, the timer: time slice used
;                             up or a more important task ready
;   scheduler_interrupt_exit  involuntary, an interrupt woke a more
;                             important task
;____________________________________________________________
    include "hardware.i"

    section "CODE",code

    xdef _task_yield
    xdef _task_run_first
    xdef _scheduler_trap_handler
    xdef _scheduler_isr
    xdef _scheduler_interrupt_exit
    xref _syscall_table
    xref _syscall_count
    xref _current
    xref _scheduler_next
    xref _scheduler_tick    
    xref _need_reschedule

TASK_SSP equ 0                  ; Offset of ssp in Task
TASK_USP equ 4                  ; Offset of usp in Task
TASK_KILL_REQUESTED equ 8       ; Offset of kill_requested in Task
SR_SUPERVISOR_BIT equ 5         ; S in the high byte of SR (bit 13)
SAVED_SR equ 15*4               ; Offset of the stacked SR after SaveRegisters
SR_MASK  equ $0700              ; Interrupt mask bits of SR
TIMER_MASK equ $0300            ; Mask that blocks the timer (level 3)
ENOSYS   equ 38                 ; No such system call, as in errors.h

;____________________________________________________________
;
; Save the registers on top of the SR/PC frame
;____________________________________________________________
    macro SaveRegisters
    movem.l d0-d7/a0-a6,-(sp)
    endm

;____________________________________________________________
;
; Restore the user stack pointer of current. Uses a0 and a1,
; which are saved by SaveRegisters.
;____________________________________________________________
    macro RestoreUsp
    move.l _current,a0
    move.l TASK_USP(a0),a1
    move.l a1,usp               ; usp = current->usp
    endm

;____________________________________________________________
;
; Store the stack pointers in current->ssp and current->usp,
; let the scheduler select the next task and switch to its
; stacks
;____________________________________________________________
    macro SwitchTask
    move.l _current,a0
    move.l sp,TASK_SSP(a0)      ; current->ssp = sp
    move.l usp,a1
    move.l a1,TASK_USP(a0)      ; current->usp = usp
    jsr _scheduler_next             ; Updates current
    RestoreUsp
    move.l TASK_SSP(a0),sp      ; sp = current->ssp
    endm

;____________________________________________________________
;
; The safe point for k_kill: if current has been killed and the
; exception frame at \1(sp) goes back to user mode, make it continue
; in _task_killed instead, which exits. In supervisor mode the task is
; in the middle of kernel work: it gets here again when that is done.
; Uses a0.
;____________________________________________________________
    macro CheckKilled
    move.l _current,a0
    tst.b TASK_KILL_REQUESTED(a0)
    beq.s .alive\@
    btst #SR_SUPERVISOR_BIT,\1(sp)
    bne.s .alive\@
    move.l #_task_killed,\1+2(sp)  ; The PC in the frame
.alive\@:
    endm

;____________________________________________________________
;
; Restore the registers and continue the task
;____________________________________________________________
    macro RestoreRegisters
    CheckKilled SAVED_SR        ; a0 is restored below
    movem.l (sp)+,d0-d7/a0-a6
    rte                         ; Restores SR and PC
    endm

;____________________________________________________________
;
; void task_yield(void)
;
; Save the context of the current task, let the scheduler pick
; the next task and continue running that one.
;____________________________________________________________
_task_yield:
    move.w sr,-(sp)             ; PC (from jsr) + SR = exception frame
    move.w #$2700,sr            ; No interrupts while switching
    SaveRegisters
    SwitchTask
    RestoreRegisters

;____________________________________________________________
;
; void task_run_first(void)
;
; Restore the context of the current task and run it.
;____________________________________________________________
_task_run_first:
    RestoreUsp
    move.l TASK_SSP(a0),sp      ; sp = current->ssp
    RestoreRegisters

;____________________________________________________________
;
; Timer interrupt, switches task when the time slice is used up.
;
; The CPU has pushed SR and PC, so saving the registers gives the
; same context layout as task_yield.
;____________________________________________________________
_scheduler_isr:
    SaveRegisters
    tst.b TIMERACK
    jsr _scheduler_tick             ; D0 != 0: switch task
    tst.l d0
    beq.s .resume
    SwitchTask
.resume:
    RestoreRegisters

;____________________________________________________________
;
; Interrupt exit, for interrupt handlers that can wake tasks
;
; Jumped to instead of rte, with the registers as they were when
; the interrupt came. If the handler made a task ready that is more
; important than current, switch to it now instead of at the next
; timer tick. Only if the interrupted code had the timer enabled
; (mask below 3): the timer could have switched there too. Not in
; the BIOS, an irq_save section or another interrupt handler, the
; timer switches as soon as these have ended.
;____________________________________________________________
_scheduler_interrupt_exit:
    tst.b _need_reschedule
    bne.s .switch
    rte                         ; The common case: nothing woken
.switch:
    SaveRegisters
    move.w SAVED_SR(sp),d0
    and.w #SR_MASK,d0
    cmp.w #TIMER_MASK,d0
    bhs.s .resume               ; The timer was blocked: not here
    SwitchTask
.resume:
    RestoreRegisters

;____________________________________________________________
;
; System calls, trap #0
;
; D0 - function number, index in syscall_table (syscall.c)
; D1 - argument, passed on untouched
; Returns the result in D0, -ENOSYS for an unknown function number
;____________________________________________________________
_scheduler_trap_handler:
    cmp.l _syscall_count,d0
    bhs.s .unknown              ; Unsigned: negative numbers are caught too
    lsl.l #2,d0
    lea _syscall_table,a0
    move.l (a0,d0.l),a0
    jsr (a0)
    CheckKilled 0               ; a0 is not kept by system calls
    rte
.unknown:
    moveq #-ENOSYS,d0
    rte

;____________________________________________________________
;
; Where a killed task continues in user mode (see CheckKilled):
; the exit system call, as if the program had called
; sysexit(EXIT_KILLED) itself.
;____________________________________________________________
_task_killed:
    moveq #-9,d1                ; EXIT_KILLED, syscall.h
    moveq #0,d0                 ; SYS_EXIT
    trap #0                     ; Does not return
