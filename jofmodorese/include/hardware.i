IRQV_SPI    equ $000064 ; Level 1
IRQV_LVL2   equ $000068 ; Level 2
IRQV_TIMER  equ $00006c ; Level 3
IRQV_BLANK  equ $000070 ; Level 4
IRQV_UART   equ $000074 ; Level 5
IRQV_LVL6   equ $000078 ; Level 6
IRQV_LVL7   equ $00007c ; Level 7

EXEC_BASE   equ $4
RAM_LIMIT   equ $800000

TIMERACK    equ $a00001
GFXBASE     equ $c00000
OREG        equ $d00000
IREG        equ $e00001

; Output registers
SPI_AUX     equ 1
GFX_MODE    equ 3
TIMER_ACT   equ 5
TIMER_FREQ  equ 7
OVR         equ 9
SNES        equ 11
SPI_CS      equ 13
SPI_MOSI_CLK equ 15

; GFX_MODE setting: who gets the writes to the graphics port, and drives GFXIN0/1
GFX_MODE_GRAPHICS equ 0
GFX_MODE_SOUND  equ 1       ; A sound card cascaded from the graphics card

; OVR Setting
OVR_ON      equ 0
OVR_OFF     equ $2
OVR_REG     equ (OREG+OVR)

; Timer Setting
TIMER_75HZ  equ 1
TIMER_150HZ equ 2
TIMER_300HZ equ 3

; SPI selects
SPI_CS_OFF  equ 0
SPI_CS_MMC  equ 1
SPI_CS_EXT  equ 2
SPI_CS_ROM  equ 3

GFXDATA     equ 1
GFXADDRHI   equ 3
GFXADDRLO   equ 5
GFXATTR     equ 7
GFXSCROLLY  equ 9
GFXFONTBANK equ 13
GFXCOL0R    equ 33
GFXCOL0GB   equ 35
GFXCOL1R    equ 37
GFXCOL1GB   equ 39
GFXCOL2R    equ 41
GFXCOL2GB   equ 43
GFXCOL3R    equ 45
GFXCOL3GB   equ 47

; Graphics card: 160x240 8 bits per pixel, or 320x240 4 bits per pixel (high nibble
; is the left pixel), 160 bytes per row in row order: address = y<<8 | byte column.
; Colors come from a palette RAM of 4 sets of 256 entries of $0RGB (3-3-3: the low 3
; bits of each nibble). To write entries: clear GFXPALCONTROL_DISPLAY, set the entry
; number (0-1023) in GFXADDRHI/LO, then write GFXPALRED and GFXPALDATA for each entry.
; Do it in the vertical blank: the display has no palette meanwhile.
; The card is not final, registers and bits may change (and then in emu/src/vga.h too)
; GFXDATA (auto increment), GFXADDRHI and GFXADDRLO as above
GFXCONTROL  equ 7
GFXIRQROW   equ 9           ; Raster row for the level 4 IRQ
GFXINROW    equ 11          ; Raster row that drives GFXIN1
GFXIRQACK   equ 13          ; Any write clears the IRQ
GFXPALRED   equ 15          ; $0R for the entries written by GFXPALDATA, kept until changed
GFXPALDATA  equ 17          ; $GB, writes the entry (auto increment of GFXADDR)
GFXHSCROLLLO equ 19         ; Horizontal scroll, bits 7-0, in 320 wide pixels (0-511)
GFXHSCROLLHI equ 21         ; Horizontal scroll, bit 8
GFXVSCROLL  equ 23          ; Vertical scroll in rows (0-255)
GFXIRQENABLE equ 25         ; Which IRQs reach the CPU. A CPU reset does not clear it
GFXPALCONTROL equ 27

; GFXIRQENABLE bits. The raster IRQ is latched even when disabled: write GFXIRQACK
; before enabling it
GFXIRQENABLE_INTENA equ 0   ; 1: the raster IRQ (GFXIRQROW)
GFXIRQENABLE_EXTENA equ 1   ; 1: the IRQ of a cascaded sound card

; GFXCONTROL bits
GFXCONTROL_PAGE equ 0       ; 0: display page 1, write page 0. 1: the opposite
GFXCONTROL_MODE equ 1       ; 0: 160x240 8 bits per pixel, 1: 320x240 4 bits per pixel

; GFXPALCONTROL bits
GFXPALCONTROL_BANK equ 0    ; Bits 3-0: palette bank, high nibble of the index in 4 bit mode
GFXPALCONTROL_SET equ 4     ; Bits 5-4: palette set
GFXPALCONTROL_DISPLAY equ 7 ; 1: the display uses the palette, 0: the CPU can write to it

GFX_ROW_STRIDE  equ 256     ; Bytes from one row to the next
GFX_ROW_BYTES   equ 160     ; Visible bytes of a row
GFX_ROWS        equ 240
; The page is 256 rows of 256 bytes (512x256 pixels in 4 bit mode). The picture
; starts at the scroll position and wraps around at the page edges.
GFX_PAGE_ROWS   equ 256

; Raster rows count scanline pairs, 0-262, so 0-239 are the pixel rows. They are
; compared on 8 bits only (3 also matches $103)
GFX_ROW_FIRST_BLANK equ $f0 ; First row after the visible area

; IREG bits from the graphics card (GFX_MODE_GRAPHICS). GFX_MODE_SOUND: from the sound card
IREG_GFXIN0 equ 0           ; The raster IRQ is latched, also when it is disabled
IREG_GFXIN1 equ 1           ; Raster row matches GFXINROW
GFXIN_ACTIVE_LEVEL equ 0    ; Both are active low

SYSTEM_BSS_BASE equ $000400 
ALLOCATOR_BASE  equ $001000 

    include "uart.i"