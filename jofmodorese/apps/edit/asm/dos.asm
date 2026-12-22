    include "rootlib.i"
    include "errcode.i"

    section text,code

    xdef _dosCreateCtx
    xdef _dosReadFile
    xdef _dosOpenWrite
    xdef _dosWriteFile
    xdef _dosCloseFile

    macro DOS_OPEN
        move.l a6,-(sp)
        move.l ROOTLIB_BASE,a6
    endm

    macro DOS_CLOSE
        move.l (sp)+,a6
    endm

_dosCreateCtx:
    DOS_OPEN
    jsr DOS_CREATE_CONTEXT(a6)
    DOS_CLOSE
    cmp.l #DOS_ERR_PATH_NOT_FOUND,d0
    bne.s .done
    moveq #-2,d0                ; DOS_ERROR_NOT_FOUND in dos.h
.done:
    rts

_dosReadFile:
    DOS_OPEN
    jsr DOS_READ_FILE(a6)
    DOS_CLOSE
    rts
    

; Writing files: the BIOS has no call for it, so the legacy build can not
; save. Opening for writing and writing fail, closing does nothing
_dosOpenWrite:
_dosWriteFile:
    moveq #-1,d0                ; DOS_ERROR_NOT_SUPPORTED in dos.h
    rts

_dosCloseFile:
    moveq #0,d0
    rts
