;____________________________________________________________
;
; SYSTEM.BIN - Boot menu
;
; Loaded by the BIOS boot loader as a raw image at $1000.
; Lets the user select which hunk executable to load and start:
;   1) The new kernel   (/KERNEL.EXE), default
;   2) A copy of it that is known to work (/KERNSAFE.EXE), for
;      when a new KERNEL.EXE does not
;   3) The legacy shell (/SHELL.EXE)
;   4) A hunk executable received over the serial port,
;      hex encoded and terminated by '.' (see serload.asm)
;
; At startup the default is started after COUNTDOWN_SECONDS,
; unless a key is pressed.
;
; If loading fails, or the started program returns, the menu
; is shown again.
;____________________________________________________________
    incdir "../include"
    include rootlib.i
    include psb.i
    include dirent.i
    include hardware.i

COUNTDOWN_SECONDS equ 3     ; 1-9, or 0 to wait for a key
TICKS_PER_SECOND equ 150    ; TIMER_150HZ

START equ $1000
    org START

    ; The BIOS allocator can never free the first block allocated
    ; after MemInit. Allocate a small permanent block here, so the
    ; memory of programs started from the menu can be freed.
    move.l ROOTLIB_BASE,a6
    moveq #4,d0
    jsr MEMALLOC(a6)

BootMenu:
    move.l ROOTLIB_BASE,a6
    lea MenuMsg(pc),a1
    jsr CONPUTS(a6)
    move.w Countdown,d0
    beq.s .select
    clr.w Countdown         ; Only at startup: a kernel that can not be loaded is not tried forever
    bsr WaitCountdown
    bra.s .checkKey
.select:
    lea SelectMsg(pc),a1
    jsr CONPUTS(a6)
.waitKey:
    jsr CONGETC(a6)
    tst.l d0
    bmi.s .waitKey
.checkKey:
    cmp.b #13,d0
    beq.s .kernel
    cmp.b #'1',d0
    beq.s .kernel
    cmp.b #'2',d0
    beq.s .safeKernel
    cmp.b #'3',d0
    beq.s .legacy
    cmp.b #'4',d0
    beq.s .serial
    bra.s .waitKey
.kernel:
    lea KernelPath(pc),a1
    bra.s .boot
.safeKernel:
    lea SafeKernelPath(pc),a1
    bra.s .boot
.legacy:
    lea ShellPath(pc),a1
.boot:
    bsr LoadAndRun
    bra.s BootMenu
.serial:
    bsr SerialLoadAndRun
    bra.s BootMenu

;____________________________________________________________
;
; Count down the seconds until the first choice is started. Any
; key stops it. The timer is only used here: its interrupt is
; off, and the vectors are as before, when this returns
;
; Input:  D0: Seconds, 1-9
;         A6: ROOTLIB_BASE
; Output: D0: The key, or 13 (Enter) when the time is up
;____________________________________________________________
WaitCountdown:
    move.w d0,d3            ; Seconds left in D3
    move.w sr,-(sp)
    move.l IRQV_TIMER.w,-(sp)
    move.l IRQV_BLANK.w,-(sp)
    move.l #TimerISR,IRQV_TIMER.w
    move.l #BlankISR,IRQV_BLANK.w
    move.b #TIMER_150HZ,OREG+TIMER_FREQ
    move.b #0,OREG+TIMER_ACT
    move.b #1,OREG+TIMER_ACT
    move.w #$2200,sr        ; Accept the timer (level 3). That lets level 4 in too: BlankISR
.second:
    lea CountdownMsg(pc),a1
    jsr CONPUTS(a6)
    move.b d3,d0
    add.b #'0',d0
    jsr CONPUTC(a6)
    lea CountdownEndMsg(pc),a1
    jsr CONPUTS(a6)
    clr.w Ticks
.wait:
    jsr CONGETC(a6)
    tst.l d0
    bpl.s .key
    cmp.w #TICKS_PER_SECOND,Ticks
    blo.s .wait
    subq.w #1,d3
    bne.s .second
    moveq #13,d3            ; The time is up: as if Enter was pressed
    bra.s .stopTimer
.key:
    move.l d0,d3
    lea LineBreakMsg(pc),a1
    jsr CONPUTS(a6)
    lea SelectMsg(pc),a1
    jsr CONPUTS(a6)
.stopTimer:
    move.b #0,OREG+TIMER_ACT
    tst.b TIMERACK          ; A last interrupt may be waiting
    move.l (sp)+,IRQV_BLANK.w
    move.l (sp)+,IRQV_TIMER.w
    move.w (sp)+,sr
    move.l d3,d0
    rts

TimerISR:
    addq.w #1,Ticks
    tst.b TIMERACK
    rte

BlankISR:
    move.b d0,GFXBASE+GFXIRQACK ; The graphics card: without this it interrupts forever
    rte

;____________________________________________________________
;
; Load a hunk executable and run it
;
; Input:  A1: Path to executable (zero-terminated)
; Output: -
;____________________________________________________________
LoadAndRun:
    move.l a1,a3            ; Path in A3
    move.l ROOTLIB_BASE,a6
    lea LoadingMsg(pc),a1
    jsr CONPUTS(a6)
    move.l a3,a1
    jsr CONPUTS(a6)
    lea LineBreakMsg(pc),a1
    jsr CONPUTS(a6)

    lea ProgCtx(pc),a0
    move.l a3,a1
    jsr DOS_CREATE_CONTEXT(a6)
    tst.l d0
    bne.s .loadFailed

    lea ProgCtx(pc),a0
    jsr DOS_LOAD_PROCESS(a6)
    tst.l d0
    bne.s .loadFailed

    ; A0: Process struct, first hunk is the entry point
    move.l a0,a1            ; Memory to free afterwards
    move.l ProcHunkStart(a0),a0
    bra.s RunAndFree

.loadFailed:
    lea LoadFailedMsg(pc),a1
    bra.s PrintError

;____________________________________________________________
;
; Run a loaded program and free its memory when it returns
;
; Input:  A0: Entry point
;         A1: Allocated memory to free when the program returns
; Output: -
;____________________________________________________________
RunAndFree:
    move.l a1,-(sp)         ; Save memory block
    lea ProgPsb(pc),a1      ; Empty process startup block in A1
    jsr (a0)
    move.l (sp)+,a0

    move.l ROOTLIB_BASE,a6
    jsr MEMFREE(a6)         ; Free program memory
    lea ExitMsg(pc),a1
    jsr CONPUTS(a6)
    rts

;____________________________________________________________
;
; Print error message followed by error code
;
; Input:  A1: Message
;         D0: Error code
; Output: -
;____________________________________________________________
PrintError:
    move.l d0,d2
    move.l ROOTLIB_BASE,a6
    jsr CONPUTS(a6)
    move.l d2,d0
    jsr CONPUTHEX32(a6)
    lea LineBreakMsg(pc),a1
    jsr CONPUTS(a6)
    rts

    include serload.asm

ShellPath:
    dc.b "/SHELL.EXE",0
KernelPath:
    dc.b "/KERNEL.EXE",0
SafeKernelPath:
    dc.b "/KERNSAFE.EXE",0
MenuMsg:
    dc.b 13,10,"Jofmodore SE boot menu",13,10
    dc.b "  1) New Kernel (default)",13,10
    dc.b "  2) New Kernel, safe mode",13,10
    dc.b "  3) Legacy shell",13,10
    dc.b "  4) Receive executable over serial",13,10,0
SelectMsg:
    dc.b "Select [1]: ",0
CountdownMsg:
    dc.b 13,"Starting 1 in ",0
CountdownEndMsg:
    dc.b " s, press a key to stop ",0
LoadingMsg:
    dc.b 13,10,"Loading ",0
LoadFailedMsg:
    dc.b "Load failed, error ",0
ExitMsg:
    dc.b 13,10,"Program exited",13,10,0
LineBreakMsg:
    dc.b 13,10,0
    even
Countdown:                  ; Seconds, 0 when it has been done
    dc.w COUNTDOWN_SECONDS
Ticks:                      ; Counted by TimerISR
    dc.w 0
ProgCtx:
    blk.b PCTX_SIZEOF,0
ProgPsb:
    blk.b PsbSizeOf,0
