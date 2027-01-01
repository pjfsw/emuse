;____________________________________________________________
;
; The DriverHeader of a driver, see kernel/include/driver.h. It
; is linked first, so it is at the start of the first hunk.
;____________________________________________________________
    section "CODE",code

    xdef _driver_header
    xref _driver_name
    xref _driver_start
    xref _driver_stop
    xref _driver_control

DRIVER_VERSION equ 2                ; As in driver.h

_driver_header:
    moveq #-1,d0                    ; These two are DRIVER_MAGIC. As a
    rts                             ; program it just exits
    dc.w DRIVER_VERSION
    dc.w 0
    dc.l _driver_name
    dc.l _driver_start
    dc.l _driver_stop
    dc.l _driver_control
