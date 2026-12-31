;____________________________________________________________
;
; The VGA card as a text screen: 320x240 pixels, 16 colors,
; and characters that are 4 or 6 pixels wide. All that touches the
; VGA card is here, vga.c decides what to draw.
;
; The CPU can only write to the page that is not displayed. What
; is drawn must be drawn again after vga_card_flip, to have
; both pages the same.
;
; Only one task at a time: the VGA card has one address counter. The
; interrupts can stay on.
;____________________________________________________________
    include "hardware.i"

    section "CODE",code

    xdef _vga_card_init
    xdef _vga_card_clear
    xdef _vga_card_flip
    xdef _vga_card_scroll
    xdef _vga_card_enable_interrupt
    xdef _vga_card_disable_interrupt
    xdef _vga_card_acknowledge_interrupt
    xdef _vga_card_draw
    xdef _vga_card_fill
    xdef _vga_card_width
    xdef _vga_card_height

GROUP               equ 8           ; Characters in one turn of the unrolled loop
GROUP_SHIFT         equ 3
CHARACTER_CODE      equ 14          ; Bytes of code for one of them
WIDE_CHARACTER_CODE equ 22          ; The same for 6 pixels
WIDE_CELL_BYTES     equ 3
FILL_GROUP          equ 16          ; Bytes in one turn of the loop that fills
FILL_GROUP_SHIFT    equ 4
FONT_CHARACTERS     equ 128         ; As in vga.c
PALETTE_ENTRIES     equ 16
COLORS_MADE_BIT     equ 8           ; In run_color: the tables are made

; Registers relative to the data port, which is what A5 points at
DATA                equ GFXBASE+GFXDATA
ADDRHI              equ GFXADDRHI-GFXDATA
ADDRLO              equ GFXADDRLO-GFXDATA

;____________________________________________________________
;
; void vga_card_init(void)
;
; Set the mode and the colors, and clear the screen
;____________________________________________________________
_vga_card_init:
    move.b #GFX_MODE_GRAPHICS,OREG+GFX_MODE
    lea GFXBASE,a1
    move.b #0,GFXIRQENABLE(a1)
    move.b #0,GFXHSCROLLLO(a1)
    move.b #0,GFXHSCROLLHI(a1)
    move.b #0,GFXVSCROLL(a1)
    move.b #1<<GFXCONTROL_MODE,control
    move.b control,GFXCONTROL(a1)

    move.b #0,GFXPALCONTROL(a1)     ; The palette to the CPU
    move.b #0,GFXADDRHI(a1)
    move.b #0,GFXADDRLO(a1)
    lea palette(pc),a0
    moveq #PALETTE_ENTRIES-1,d0
.entry:
    move.b (a0)+,GFXPALRED(a1)
    move.b (a0)+,GFXPALDATA(a1)
    dbra d0,.entry
    move.b #1<<GFXPALCONTROL_DISPLAY,GFXPALCONTROL(a1)  ; Set 0, bank 0

;____________________________________________________________
;
; void vga_card_clear(void)
;
; Both pages black, also the rows outside the picture
;____________________________________________________________
_vga_card_clear:
    bsr.s .clearPage
    bsr.s _vga_card_flip
.clearPage:
    lea DATA,a1
    move.w #GFX_PAGE_ROWS-1,d0
.row:
    move.b d0,ADDRHI(a1)
    move.b #0,ADDRLO(a1)
    move.w #(GFX_ROW_BYTES/GROUP)-1,d1
.bytes:
    rept GROUP
    move.b #0,(a1)
    endr
    dbra d1,.bytes
    dbra d0,.row
    rts

;____________________________________________________________
;
; void vga_card_flip(void)
;
; Display the page that was drawn, and draw on the other. Not
; synchronized with the picture: text that appears in the middle
; of a frame is not seen as such
;____________________________________________________________
_vga_card_flip:
    eor.b #1<<GFXCONTROL_PAGE,control
    move.b control,GFXBASE+GFXCONTROL
    rts

;____________________________________________________________
;
; void vga_card_scroll(REG("d0") int y)
;
; The picture starts at pixel row y (0-255) of the page
;____________________________________________________________
_vga_card_scroll:
    move.b d0,GFXBASE+GFXVSCROLL
    rts

;____________________________________________________________
;
; void vga_card_enable_interrupt(void)
;
; Interrupt at the first row after the picture, 60 times a second
;____________________________________________________________
_vga_card_enable_interrupt:
    lea GFXBASE,a0
    move.b #GFX_ROW_FIRST_BLANK,GFXIRQROW(a0)
    move.b #0,GFXIRQACK(a0)         ; An old one can be waiting
    move.b #1<<GFXIRQENABLE_INTENA,GFXIRQENABLE(a0)
    rts

;____________________________________________________________
;
; void vga_card_disable_interrupt(void)
;____________________________________________________________
_vga_card_disable_interrupt:
    move.b #0,GFXBASE+GFXIRQENABLE
    rts

;____________________________________________________________
;
; int vga_card_acknowledge_interrupt(void)
;
; Returns 0 if the VGA card has not interrupted, otherwise 1, and
; then it is acknowledged
;____________________________________________________________
_vga_card_acknowledge_interrupt:
    moveq #0,d0
    btst #IREG_GFXIN0,IREG          ; Low when it has
    bne.s .notMine
    move.b d0,GFXBASE+GFXIRQACK
    moveq #1,d0
.notMine:
    rts

;____________________________________________________________
;
; void vga_card_draw(REG("a0") const uint8_t *text, REG("d0") int count,
;                    REG("d1") int x, REG("d2") int y,
;                    REG("d3") int color, REG("a1") const uint8_t *font,
;                    REG("d4") int height, REG("d5") int cell_bytes)
;
; Draw count (at least 1) characters from byte x (2 pixels each) and
; pixel row y of the page, which wraps around at 256. color:
; background in the high nibble, foreground in the low. cell_bytes:
; bytes in a row of a character, 2 or 3. font: for each of the height
; rows, the left 4 pixels of FONT_CHARACTERS characters. With 3 bytes,
; then also the 2 pixels to the right of them.
;____________________________________________________________
_vga_card_draw:
    movem.l d2-d7/a2-a5,-(sp)
    move.w d5,character_bytes       ; make_colors uses the register
    lea run_left,a2
    lea run_right,a3
    bset #COLORS_MADE_BIT,d3
    cmp.w run_color,d3
    beq.s .colorsMade
    bsr make_colors
.colorsMade:
    lea DATA,a5
    subq.w #1,d4

    ; The first turn draws the characters over a whole number of groups
    move.w d0,d3
    lsr.w #GROUP_SHIFT,d3           ; D3: whole groups after it
    moveq #GROUP-1,d5
    and.w d0,d5
    cmp.w #WIDE_CELL_BYTES,character_bytes
    beq .wide
    mulu #CHARACTER_CODE,d5
    lea .groupEnd(pc),a4
    sub.w d5,a4                     ; A4: where the first turn starts
    moveq #0,d5
    moveq #0,d6
.row:
    move.b d2,ADDRHI(a5)
    move.b d1,ADDRLO(a5)
    move.w d3,d7
    jmp (a4)
.group:
    rept GROUP                      ; CHARACTER_CODE bytes, 58 cycles each
    move.b (a0)+,d5
    move.b (a1,d5.w),d6
    move.b (a2,d6.w),(a5)
    move.b (a3,d6.w),(a5)
    endr
.groupEnd:
    dbra d7,.group
    sub.w d0,a0
    lea FONT_CHARACTERS(a1),a1
    addq.b #1,d2                    ; Byte: wraps around at the end of the page
    dbra d4,.row
    movem.l (sp)+,d2-d7/a2-a5
    rts

    ; A1 is in the middle of the two tables of a row, so both are in reach
.wide:
    lea FONT_CHARACTERS/2(a1),a1
    mulu #WIDE_CHARACTER_CODE,d5
    lea .wideGroupEnd(pc),a4
    sub.w d5,a4
    moveq #0,d5
    moveq #0,d6
.wideRow:
    move.b d2,ADDRHI(a5)
    move.b d1,ADDRLO(a5)
    move.w d3,d7
    jmp (a4)
.wideGroup:
    rept GROUP                      ; WIDE_CHARACTER_CODE bytes, 90 cycles each
    move.b (a0)+,d5
    move.b -FONT_CHARACTERS/2(a1,d5.w),d6
    move.b (a2,d6.w),(a5)
    move.b (a3,d6.w),(a5)
    move.b FONT_CHARACTERS/2(a1,d5.w),d6
    move.b (a3,d6.w),(a5)           ; The table for the right 2 of 4 pixels
    endr
.wideGroupEnd:
    dbra d7,.wideGroup
    sub.w d0,a0
    lea 2*FONT_CHARACTERS(a1),a1
    addq.b #1,d2
    dbra d4,.wideRow
    movem.l (sp)+,d2-d7/a2-a5
    rts

;____________________________________________________________
;
; void vga_card_fill(REG("d0") int bytes, REG("d1") int x,
;                    REG("d2") int y, REG("d3") int color,
;                    REG("d4") int height)
;
; Fill bytes (at least 1) in each row with the background of color,
; much faster than drawing spaces. The rest as vga_card_draw
;____________________________________________________________
_vga_card_fill:
    movem.l d2-d5,-(sp)
    lea DATA,a1
    lsr.b #4,d3
    move.b d3,d5
    lsl.b #4,d5
    or.b d5,d3                      ; D3: 2 background pixels
    subq.w #1,d4

    ; The first turn fills the bytes over a whole number of groups
    moveq #FILL_GROUP-1,d5
    and.w d0,d5
    lsr.w #FILL_GROUP_SHIFT,d0      ; D0: whole groups after it
    add.w d5,d5                     ; An instruction of 2 bytes for each
    lea .groupEnd(pc),a0
    sub.w d5,a0                     ; A0: where the first turn starts
.row:
    move.b d2,ADDRHI(a1)
    move.b d1,ADDRLO(a1)
    move.w d0,d5
    jmp (a0)
.group:
    rept FILL_GROUP
    move.b d3,(a1)
    endr
.groupEnd:
    dbra d5,.group
    addq.b #1,d2                    ; Byte: wraps around at the end of the page
    dbra d4,.row
    movem.l (sp)+,d2-d5
    rts

;____________________________________________________________
;
; Make the tables from 4 pixels to their 2 bytes in a color
;
; Input:  D3.W: color, A2: run_left, A3: run_right
; Uses:   D5-D7/A4
;____________________________________________________________
make_colors:
    move.w d3,run_color
    lea pair_bytes,a4
    move.w d3,d5
    lsr.b #4,d5                     ; D5: background
    moveq #15,d6
    and.w d3,d6                     ; D6: foreground
    move.b d5,d7
    lsl.b #4,d7
    or.b d5,d7
    move.b d7,(a4)                  ; %00
    move.b d5,d7
    lsl.b #4,d7
    or.b d6,d7
    move.b d7,1(a4)                 ; %01
    move.b d6,d7
    lsl.b #4,d7
    or.b d5,d7
    move.b d7,2(a4)                 ; %10
    move.b d6,d7
    lsl.b #4,d7
    or.b d6,d7
    move.b d7,3(a4)                 ; %11
    moveq #15,d5
.pixels:
    move.w d5,d6
    lsr.w #2,d6
    move.b (a4,d6.w),(a2,d5.w)
    moveq #3,d6
    and.w d5,d6
    move.b (a4,d6.w),(a3,d5.w)
    dbra d5,.pixels
    rts

    cnop 0,2
_vga_card_width:     dc.w GFX_ROW_BYTES*2
_vga_card_height:    dc.w GFX_ROWS

; $0RGB, 3 bits for each: black, red, green, brown, blue, magenta, cyan, light gray, and brighter
palette:
    dc.w $000,$500,$050,$520,$005,$505,$055,$555
    dc.w $222,$722,$272,$772,$227,$727,$277,$777

    section "BSS",bss

run_color:  ds.w 1                  ; The color run_left and run_right are for
run_left:   ds.b 16
run_right:  ds.b 16
character_bytes: ds.w 1
pair_bytes: ds.b 4                  ; 2 pixels in each combination of the colors
control:    ds.b 1                  ; What is in GFXCONTROL: it can not be read
    even
