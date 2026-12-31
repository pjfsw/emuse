;____________________________________________________________
;
; TEXTTEST - Is the bitmap graphics card fast enough for text?
;
; Draws text in the 320x240 mode, 4 bits per pixel, and measures
; how long it takes, with three fonts:
;
;   1) 4x8:   80x30 characters
;   2) 4x10:  80x24 characters
;   3) 6x8:   53x30 characters
;
;   one page:    each character drawn once, as if the CPU could
;                write to the page that is displayed
;   both pages:  as the card works now: draw on the page that is
;                not displayed, switch pages, draw the same again
;
; The time is measured with the timer of the SBC (300 Hz), so the
; measurements also run on a board without the graphics card.
; Each font is measured the first time it is chosen.
;
; Keys: 1-3 chooses the font, s scrolls a listing as fast as it
; can until the next key, q quits
;
; Build:  tools/hunk.sh jofmodorese/apps/texttest/texttest.asm
; Start from the legacy shell, or with 4) Receive executable in
; the SYSTEM.BIN boot menu
;____________________________________________________________
    incdir ../../include
    include hardware.i
    include rootlib.i

MAX_COLUMNS         equ 80
MAX_FONT_ROWS       equ 10
MAX_CELL_BYTES      equ 3                           ; 6 pixels
FONTS               equ 3
SHORT_LENGTH        equ 40                          ; Characters in a typical line of a listing
FIRST_CHARACTER     equ 32
LAST_CHARACTER      equ 126
CHARACTERS          equ 256
COLORS              equ 16
ATTRIBUTES          equ COLORS*COLORS
PIXEL_PATTERNS      equ 16                          ; 4 pixels
FONT_TABLE_STRIDE   equ MAX_CELL_BYTES*CHARACTERS   ; From one font row to the next
MAX_REPORTS         equ 9
REPORTS_SIZE        equ MAX_REPORTS*MAX_COLUMNS

NORMAL_COLOR        equ $07                         ; Background in the high nibble, foreground in the low
TICKS_PER_SECOND    equ 300

VIEW                equ 1<<GFXCONTROL_MODE

; Registers relative to the data port, which is what A5 points at
DATA                equ GFXBASE+GFXDATA
ADDRHI              equ GFXADDRHI-GFXDATA
ADDRLO              equ GFXADDRLO-GFXDATA
CONTROL             equ GFXCONTROL-GFXDATA
VSCROLL             equ GFXVSCROLL-GFXDATA
HSCROLLLO           equ GFXHSCROLLLO-GFXDATA
HSCROLLHI           equ GFXHSCROLLHI-GFXDATA
IRQENABLE           equ GFXIRQENABLE-GFXDATA
PALRED              equ GFXPALRED-GFXDATA
PALDATA             equ GFXPALDATA-GFXDATA
PALCONTROL          equ GFXPALCONTROL-GFXDATA

;____________________________________________________________
;
; Measure a routine: MEASURE text,routine,repeats
; (repeats*3 must fit in 16 bits)
;____________________________________________________________
    macro MEASURE
    move.l #\1,a0
    move.l #\2,a1
    move.w #\3,d0
    bsr Measure
    endm

    code

Main:
    move.l ROOTLIB_BASE,a6
    lea DATA,a5
    bsr MakeColorTables
    bsr InitCard
    moveq #FONTS-1,d0
    lea Measured,a0
.notMeasured:
    clr.b (a0)+
    dbra d0,.notMeasured
    moveq #0,d0
.showFont:
    bsr ShowFont
.command:
    jsr CONGETC(a6)
    tst.l d0
    bmi.s .command
.key:
    cmp.b #'q',d0
    beq.s .quit
    cmp.b #'s',d0
    beq.s .scroll
    sub.b #'1',d0
    cmp.b #FONTS,d0
    bhs.s .command
    and.w #$ff,d0
    bra.s .showFont
.scroll:
    bsr ListingLine
    jsr CONGETC(a6)
    tst.l d0
    bmi.s .scroll
    bra.s .key
.quit:
    moveq #0,d0
    rts

;____________________________________________________________
;
; Choose a font, measure it if it is the first time, and show
; the results
;
; Input:  D0.W: Font, 0-2
;____________________________________________________________
ShowFont:
    move.w d0,FontNumber
    mulu #REPORTS_SIZE,d0
    lea Reports,a0
    add.l d0,a0
    move.l a0,FontReports
    move.w FontNumber,d0
    lsl.w #2,d0
    lea Fonts,a0
    move.l (a0,d0.w),a0
    bsr MakeFontTables
    bsr MakeLines

    lea Measured,a0
    add.w FontNumber,a0
    tst.b (a0)
    bne ShowResults
    move.b #1,(a0)
    bsr StartTimer
    clr.w ReportCount
    move.w FontNumber,d0
    lsl.w #2,d0
    lea FontNames,a0
    move.l (a0,d0.w),a0
    bsr Report
    MEASURE LineOneMsg,LineOnePage,200
    MEASURE LineBothMsg,LineBothPages,200
    MEASURE ColorOneMsg,ColorLineOnePage,200
    MEASURE ColorBothMsg,ColorLineBothPages,200
    MEASURE ListingMsg,ListingLine,200
    MEASURE ScreenOneMsg,ScreenOnePage,10
    MEASURE ScreenBothMsg,ScreenBothPages,10
    MEASURE CharacterMsg,TypedCharacter,2000
    bsr StopTimer
    lea KeyMsg,a1
    jsr CONPUTS(a6)
    bra ShowResults

;____________________________________________________________
;
; Run a routine many times, report the time for one
;
; Input:  A0: Text, A1: Routine, D0: Repeats
;____________________________________________________________
Measure:
    move.l a0,-(sp)
    move.w d0,-(sp)
    move.w d0,Repeats
    move.l a1,Routine
    clr.w TopRow
    clr.w Ticks
.edge:
    tst.w Ticks                 ; Start at a tick
    beq.s .edge
    clr.w Ticks
.repeat:
    move.l Routine,a1
    jsr (a1)
    subq.w #1,Repeats
    bne.s .repeat
    move.w Ticks,d1

    ; Microseconds = ticks*1000000/(300*repeats) = ticks*10000/(3*repeats)
    mulu #1000000/(TICKS_PER_SECOND/3),d1
    move.w (sp)+,d2
    mulu #3,d2
    bsr DivideLong
    move.l (sp)+,a0
    lea ReportLine,a2
.copy:
    move.b (a0)+,(a2)+
    bne.s .copy
    subq.l #1,a2

    ; As milliseconds with 3 decimals, 7 characters
    lea 7(a2),a2
    clr.b (a2)
    move.l a2,a3
    moveq #6,d3
.digit:
    cmp.w #3,d3
    bne.s .notPoint
    move.b #'.',-(a2)
    bra.s .nextDigit
.notPoint:
    moveq #10,d2
    bsr DivideLong              ; D1: quotient, D0: remainder
    add.b #'0',d0
    move.b d0,-(a2)
.nextDigit:
    dbra d3,.digit
    moveq #1,d3                 ; Spaces instead of leading zeros, up to the one before the point
.blank:
    cmp.b #'0',(a2)
    bne.s .blanked
    move.b #' ',(a2)+
    dbra d3,.blank
.blanked:
    move.b #' ',(a3)+
    move.b #'m',(a3)+
    move.b #'s',(a3)+
    clr.b (a3)
    lea ReportLine,a0

;____________________________________________________________
;
; Send a line to the console, and keep it for the results page
;
; Input:  A0: Text
;____________________________________________________________
Report:
    move.l a0,-(sp)
    move.l a0,a1
    jsr CONPUTS(a6)
    lea LineBreakMsg,a1
    jsr CONPUTS(a6)
    move.l (sp)+,a0
    move.w ReportCount,d0
    addq.w #1,ReportCount
    mulu #MAX_COLUMNS,d0
    move.l FontReports,a1
    add.l d0,a1

;____________________________________________________________
;
; Copy a text, filled up with spaces to a whole line
;
; Input:  A0: Text, A1: MAX_COLUMNS bytes
;____________________________________________________________
PadLine:
    moveq #MAX_COLUMNS-1,d1
.copy:
    move.b (a0)+,d0
    beq.s .fill
    move.b d0,(a1)+
    dbra d1,.copy
    rts
.fill:
    move.b #' ',(a1)+
    dbra d1,.fill
    rts

;____________________________________________________________
;
; Input:  D1.L: Dividend, D2.W: Divisor
; Output: D1.L: Quotient, D0.W: Remainder
;____________________________________________________________
DivideLong:
    move.l d3,-(sp)
    move.w d1,d3
    clr.w d1
    swap d1
    divu d2,d1
    move.w d1,d0                ; High word of the quotient
    move.w d3,d1                ; Remainder:low word
    divu d2,d1
    move.l d1,d3
    swap d1
    move.w d1,d3                ; Remainder
    swap d1
    swap d0
    move.w d1,d0
    move.l d0,d1
    move.w d3,d0
    move.l (sp)+,d3
    rts

;____________________________________________________________
;
; What is measured. A5: DATA
;____________________________________________________________
; A line somewhere on the upper half of the screen, in D7
TestRow:
    move.w Repeats,d7
    and.w #7,d7
    mulu FontHeight,d7
    rts

LineOnePage:
    bsr.s TestRow
    lea TestLine,a0
    move.w Columns,d3
    bra DrawLine

LineBothPages:
    bsr.s LineOnePage
    bsr FlipPages
    bra.s LineOnePage

ColorLineOnePage:
    bsr.s TestRow
    lea TestLine,a0
    lea TestAttributes,a4
    bra DrawColorLine

ColorLineBothPages:
    bsr.s ColorLineOnePage
    bsr FlipPages
    bra.s ColorLineOnePage

ScreenOnePage:
    lea TestLine,a0
    move.w Columns,d3
    moveq #0,d7
.line:
    bsr DrawLine
    add.w FontHeight,d7
    cmp.w #GFX_ROWS,d7
    bne.s .line
    rts

ScreenBothPages:
    bsr.s ScreenOnePage
    bsr FlipPages
    bra.s ScreenOnePage

; One character on different places, as when typing
TypedCharacter:
    bsr.s TestRow
    move.w Repeats,d6
    and.w #31,d6                ; Column
    moveq #'A',d0
    bsr DrawCharacter
    bsr.s FlipPages
    bra DrawCharacter

; A line at the bottom and scroll: drawn below the picture on both
; pages first, so nothing is seen before it is complete
ListingLine:
    lea ListingText,a0
    moveq #SHORT_LENGTH,d3      ; On to ScrollLine

;____________________________________________________________
;
; Add a line at the bottom of the screen
;
; Input:  A0: Text, D3.W: Its length
;____________________________________________________________
ScrollLine:
    move.w TopRow,d7
    add.w #GFX_ROWS,d7          ; DrawLine wraps around at the end of the page
    bsr DrawLine
    bsr.s FlipPages
    bsr DrawLine
    move.w TopRow,d0
    add.w FontHeight,d0
    and.w #GFX_PAGE_ROWS-1,d0
    move.w d0,TopRow
    move.b d0,VSCROLL(a5)
    rts

; Display the page that was written, write to the other. Not
; synchronized: a character that appears in the middle of a
; frame is not visible as such
FlipPages:
    eor.b #1<<GFXCONTROL_PAGE,ControlShadow
    move.b ControlShadow,CONTROL(a5)
    rts

;____________________________________________________________
;
; Draw one character in the normal color
;
; Input:  D0.W: Character, D6.W: Column, D7.W: Pixel row in the page
;____________________________________________________________
DrawCharacter:
    lea NormalBytes,a1
    lea CHARACTERS(a1),a2
    lea 2*CHARACTERS(a1),a3
    move.w #FONT_TABLE_STRIDE,d5
    move.w d7,d2
    move.w d6,d3
    mulu CellBytes,d3
    move.w FontHeight,d4
    subq.w #1,d4
    cmp.w #MAX_CELL_BYTES,CellBytes
    beq.s .wideRow
.row:
    move.b d2,ADDRHI(a5)
    move.b d3,ADDRLO(a5)
    move.b (a1,d0.w),(a5)
    move.b (a2,d0.w),(a5)
    add.w d5,a1
    add.w d5,a2
    addq.b #1,d2
    dbra d4,.row
    rts
.wideRow:
    move.b d2,ADDRHI(a5)
    move.b d3,ADDRLO(a5)
    move.b (a1,d0.w),(a5)
    move.b (a2,d0.w),(a5)
    move.b (a3,d0.w),(a5)
    add.w d5,a1
    add.w d5,a2
    add.w d5,a3
    addq.b #1,d2
    dbra d4,.wideRow
    rts

;____________________________________________________________
;
; Draw a line in the normal color
;
; Input:  A0: Text, D3.W: Its length, only spaces are drawn after it
;         D7.W: Pixel row in the page (wraps around at the end)
;
; All characters and spaces of a line are unrolled. The first
; ones are jumped over, to draw as many as needed.
;____________________________________________________________
    macro DRAW_LINE             ; \1: bytes per character, \2: the most characters
    movem.l d0-d7/a0-a4/a6,-(sp)
    lea NormalBytes,a1          ; For each font row: a table for each byte of a character
    lea CHARACTERS(a1),a2
    lea 2*CHARACTERS(a1),a3
    move.w d3,d0
    mulu #(.charactersEnd\@-.characters\@)/\2,d0
    lea .charactersEnd\@,a4
    sub.w d0,a4
    move.w d3,d0
    mulu #\1,d0
    sub.w #GFX_ROW_BYTES,d0      ; Minus the bytes of the spaces
    add.w d0,d0                 ; 2 bytes for each MOVE
    lea .spacesEnd\@,a6
    add.w d0,a6
    moveq #0,d0
    move.w #FONT_TABLE_STRIDE,d5
    moveq #(NORMAL_COLOR>>4)*$11,d4
    move.w FontHeight,d6
    subq.w #1,d6
.row\@:
    move.b d7,ADDRHI(a5)
    move.b #0,ADDRLO(a5)
    jmp (a4)
.characters\@:
    rept \2
    move.b (a0)+,d0
    move.b (a1,d0.w),(a5)
    move.b (a2,d0.w),(a5)
    ifeq \1-3
    move.b (a3,d0.w),(a5)
    endc
    endr
.charactersEnd\@:
    jmp (a6)
    rept GFX_ROW_BYTES
    move.b d4,(a5)
    endr
.spacesEnd\@:
    sub.w d3,a0
    add.w d5,a1
    add.w d5,a2
    ifeq \1-3
    add.w d5,a3
    endc
    addq.b #1,d7
    dbra d6,.row\@
    movem.l (sp)+,d0-d7/a0-a4/a6
    rts
    endm

DrawLine:
    cmp.w #MAX_CELL_BYTES,CellBytes
    beq DrawWideLine
    DRAW_LINE 2,80
DrawWideLine:
    DRAW_LINE 3,53

;____________________________________________________________
;
; Draw a line where each character can have its own colors
;
; Input:  A0: Text (a whole line), D7.W: Pixel row in the page
;         A4: A word for each character, the color byte << 4
;____________________________________________________________
DrawColorLine:
    movem.l d0-d7/a0-a4/a6,-(sp)
    lea FontPixels,a1
    move.w #FONT_TABLE_STRIDE,d5
    moveq #0,d0
    move.w FontHeight,d6
    subq.w #1,d6
    cmp.w #MAX_CELL_BYTES,CellBytes
    beq .wide

    ; 4 pixels wide: the font row and the colors give both bytes
    lea ColorLeft,a2
    lea ColorRight,a3
.row:
    move.b d7,ADDRHI(a5)
    move.b #0,ADDRLO(a5)
    rept 80
    move.b (a0)+,d0
    move.w (a4)+,d1
    or.b (a1,d0.w),d1
    move.b (a2,d1.w),(a5)
    move.b (a3,d1.w),(a5)
    endr
    lea -80(a0),a0
    lea -2*80(a4),a4
    add.w d5,a1
    addq.b #1,d7
    dbra d6,.row
    movem.l (sp)+,d0-d7/a0-a4/a6
    rts

    ; 6 pixels wide: each byte is looked up by itself, or the tables would be 48 KB
.wide:
    lea CHARACTERS(a1),a2
    lea 2*CHARACTERS(a1),a3
    lea ColorRight,a6
.wideRow:
    move.b d7,ADDRHI(a5)
    move.b #0,ADDRLO(a5)
    rept 53
    move.b (a0)+,d0
    move.w (a4)+,d2
    move.w d2,d1
    or.b (a1,d0.w),d1
    move.b (a6,d1.w),(a5)
    move.w d2,d1
    or.b (a2,d0.w),d1
    move.b (a6,d1.w),(a5)
    or.b (a3,d0.w),d2
    move.b (a6,d2.w),(a5)
    endr
    move.b #(NORMAL_COLOR>>4)*$11,(a5)      ; 2 pixels are left at the edge
    lea -53(a0),a0
    lea -2*53(a4),a4
    add.w d5,a1
    add.w d5,a2
    add.w d5,a3
    addq.b #1,d7
    dbra d6,.wideRow
    movem.l (sp)+,d0-d7/a0-a4/a6
    rts

;____________________________________________________________
;
; Results, sample texts and the colors on the screen
;____________________________________________________________
ShowResults:
    bsr.s DrawResults
    bsr FlipPages
    clr.w TopRow
    move.b #0,VSCROLL(a5)
    bsr.s DrawResults
    rts

DrawResults:
    lea EmptyMsg,a0
    moveq #0,d3
    moveq #0,d7
.clear:
    bsr DrawLine                ; Past the end it wraps around: the whole page is cleared
    add.w FontHeight,d7
    cmp.w #GFX_PAGE_ROWS,d7
    blo.s .clear

    move.w Columns,d3
    moveq #0,d7
    move.l FontReports,a0
    moveq #MAX_REPORTS-1,d6
.report:
    bsr DrawLine
    lea MAX_COLUMNS(a0),a0
    add.w FontHeight,d7
    dbra d6,.report

    lea SampleText,a0
.sample:
    add.w FontHeight,d7
    tst.b (a0)
    beq.s .samplesDone
.sampleLine:
    bsr.s WrapLine
    move.l a0,-(sp)
    lea LineBuffer,a0
    bsr DrawLine
    move.l (sp)+,a0
    add.w FontHeight,d7
    tst.b (a0)
    bne.s .sampleLine
    addq.l #1,a0
    sub.w FontHeight,d7         ; No empty line between the samples
    bra.s .sample
.samplesDone:

    ; 16 foreground colors on black, and on blue
    lea ColorText,a0
    lea ColorAttributes,a4
    bsr DrawColorLine
    add.w FontHeight,d7
    lea 2*MAX_COLUMNS(a4),a4
    bra DrawColorLine

;____________________________________________________________
;
; Take as many whole words as there is room for in a line
;
; Input:  A0: Text, D3.W: Columns
; Output: A0: The rest of the text, LineBuffer: The line
;____________________________________________________________
WrapLine:
    movem.l d0-d2/a1-a2,-(sp)
    move.l a0,a1
    move.l a0,a2                ; End of the last word that fits
    move.w d3,d0
.find:
    move.b (a1),d1
    beq.s .wordEnd
    cmp.b #' ',d1
    bne.s .next
.wordEnd:
    move.l a1,a2
    tst.b d1
    beq.s .copy
.next:
    addq.l #1,a1
    dbra d0,.find
.copy:
    lea LineBuffer,a1
    move.w d3,d0
    subq.w #1,d0
.character:
    moveq #' ',d1
    cmp.l a2,a0
    beq.s .put
    move.b (a0)+,d1
.put:
    move.b d1,(a1)+
    dbra d0,.character
    move.l a2,a0
    cmp.b #' ',(a0)
    bne.s .done
    addq.l #1,a0
.done:
    movem.l (sp)+,d0-d2/a1-a2
    rts

;____________________________________________________________
;
; The colored bytes of 4 pixels
; Index: color byte << 4 | the pixels, bit 3 is the left one
;____________________________________________________________
MakeColorTables:
    lea ColorLeft,a0
    lea ColorRight,a1
    moveq #0,d0
.color:
    move.w d0,d1
    lsr.w #4,d1                 ; Color byte
    move.w d1,d2
    lsr.w #4,d2                 ; D2: background
    and.w #COLORS-1,d1          ; D1: foreground
    moveq #3,d4                 ; Bit of the pixel, left first
    moveq #0,d5
.pixel:
    lsl.w #4,d5
    btst d4,d0
    beq.s .background
    or.w d1,d5
    bra.s .nextPixel
.background:
    or.w d2,d5
.nextPixel:
    dbra d4,.pixel
    move.b d5,(a1)+
    lsr.w #8,d5
    move.b d5,(a0)+
    addq.w #1,d0
    cmp.w #ATTRIBUTES*PIXEL_PATTERNS,d0
    bne.s .color
    rts

;____________________________________________________________
;
; Take the size from the font, and make its tables. For each font
; row they have MAX_CELL_BYTES tables of 256 characters:
;
;   NormalBytes: the bytes to draw in the normal color
;   FontPixels:  the pixels for each byte, 2 of them (6 pixels
;                wide), or all 4 in the first table (4 wide)
;
; Input:  A0: Font
;____________________________________________________________
MakeFontTables:
    move.w (a0)+,d0
    move.w d0,d1
    lsr.w #1,d1
    move.w d1,CellBytes
    moveq #0,d1
    move.w #2*GFX_ROW_BYTES,d1
    divu d0,d1
    move.w d1,Columns
    move.w (a0)+,FontHeight

    lea NormalBytes,a1          ; Characters without a picture are empty
    lea FontPixels,a2
    move.w #MAX_FONT_ROWS*FONT_TABLE_STRIDE-1,d0
.clear:
    move.b #(NORMAL_COLOR>>4)*$11,(a1)+
    clr.b (a2)+
    dbra d0,.clear

    lea ColorRight+NORMAL_COLOR*PIXEL_PATTERNS,a4
    moveq #FIRST_CHARACTER,d0
.character:
    lea NormalBytes,a1
    lea FontPixels,a2
    add.w d0,a1
    add.w d0,a2
    move.w FontHeight,d6
    subq.w #1,d6
.fontRow:
    move.b (a0)+,d1
    move.w CellBytes,d5
    subq.w #1,d5
    cmp.w #MAX_CELL_BYTES-1,d5
    beq.s .bytes
    move.b d1,d2
    lsr.b #4,d2
    move.b d2,(a2)
.bytes:
    move.l a1,a3
    move.w d5,d4
.byte:
    rol.b #2,d1                 ; The left 2 pixels first
    moveq #3,d2
    and.b d1,d2
    move.b (a4,d2.w),(a3)
    cmp.w #MAX_CELL_BYTES-1,d5
    bne.s .nextByte
    move.b d2,FontPixels-NormalBytes(a3)
.nextByte:
    lea CHARACTERS(a3),a3
    dbra d4,.byte
    lea FONT_TABLE_STRIDE(a1),a1
    lea FONT_TABLE_STRIDE(a2),a2
    dbra d6,.fontRow
    addq.w #1,d0
    cmp.w #LAST_CHARACTER+1,d0
    bne.s .character
    rts

;____________________________________________________________
;
; The lines that are drawn: all kinds of characters and colors
;____________________________________________________________
MakeLines:
    lea TestLine,a0
    lea TestAttributes,a1
    moveq #0,d0
.test:
    move.b d0,d1
    add.b #'0',d1
    move.b d1,(a0)+
    move.w d0,d1
    add.w #NORMAL_COLOR,d1
    lsl.w #4,d1
    move.w d1,(a1)+
    addq.w #1,d0
    cmp.w #MAX_COLUMNS,d0
    bne.s .test

    ; The same width for each foreground color, on black and on blue
    lea ColorAttributes,a0
    lea ColorAttributes+2*MAX_COLUMNS,a1
    lea ColorText,a2
    lea ColorNames,a3
    move.w Columns,d4
    lsr.w #4,d4                 ; D4: columns for each color
    moveq #0,d0
.color:
    move.w d0,d1
    lsl.w #4,d1
    move.w d1,d2
    or.w #$400,d2               ; Background 4
    moveq #0,d3
.column:
    moveq #' ',d5
    cmp.w #COLOR_NAME_LENGTH,d3
    bhs.s .put
    move.b (a3)+,d5
.put:
    move.b d5,(a2)+
    move.w d1,(a0)+
    move.w d2,(a1)+
    addq.w #1,d3
    cmp.w d4,d3
    bne.s .column
    addq.w #1,d0
    cmp.w #COLORS,d0
    bne.s .color
    lsl.w #4,d4                 ; Nothing in the columns that are left
.rest:
    cmp.w Columns,d4
    beq.s .done
    move.b #' ',(a2)+
    clr.w (a0)+
    clr.w (a1)+
    addq.w #1,d4
    bra.s .rest
.done:
    lea ListingMsgText,a0
    lea ListingText,a1
    bra PadLine

;____________________________________________________________
;
; 320x240 with the 16 usual terminal colors, no interrupts
;____________________________________________________________
InitCard:
    move.b #GFX_MODE_GRAPHICS,OREG+GFX_MODE
    move.b #0,IRQENABLE(a5)
    move.b #0,HSCROLLLO(a5)
    move.b #0,HSCROLLHI(a5)
    move.b #0,VSCROLL(a5)
    move.b #VIEW,ControlShadow
    move.b ControlShadow,CONTROL(a5)

    move.b #0,PALCONTROL(a5)    ; The palette to the CPU
    move.b #0,ADDRHI(a5)
    move.b #0,ADDRLO(a5)
    lea Palette,a0
    moveq #COLORS-1,d0
.entry:
    move.b (a0)+,PALRED(a5)
    move.b (a0)+,PALDATA(a5)
    dbra d0,.entry
    move.b #1<<GFXPALCONTROL_DISPLAY,PALCONTROL(a5)     ; Set 0, bank 0
    rts

StartTimer:
    move.w sr,OldSr
    move.w #$2700,sr
    move.l IRQV_TIMER.w,OldTimerVector
    move.l #TimerIsr,IRQV_TIMER.w
    move.b #TIMER_300HZ,OREG+TIMER_FREQ
    move.b #0,OREG+TIMER_ACT
    move.b #1,OREG+TIMER_ACT
    move.w #$2200,sr            ; Accept level 3 (timer) and up
    rts

StopTimer:
    move.w #$2700,sr
    move.b #0,OREG+TIMER_ACT
    tst.b TIMERACK
    move.l OldTimerVector,IRQV_TIMER.w
    move.w OldSr,sr
    rts

TimerIsr:
    addq.w #1,Ticks
    tst.b TIMERACK
    rte

; $0RGB, 3 bits for each: black, red, green, brown, blue, magenta, cyan, light gray, and brighter
Palette:
    dc.w $000,$500,$050,$520,$005,$505,$055,$555
    dc.w $222,$722,$272,$772,$227,$727,$277,$777

Fonts:          dc.l Font4x8,Font4x10,Font6x8
FontNames:      dc.l Name4x8,Name4x10,Name6x8

Font4x8:
    include ../../fonts/font4x8.i
    even
Font4x10:
    include ../../fonts/font4x10.i
    even
Font6x8:
    include ../../fonts/font6x8.i

Name4x8:        dc.b "Font 4x8, 80x30 characters",0
Name4x10:       dc.b "Font 4x10, 80x24 characters",0
Name6x8:        dc.b "Font 6x8, 53x30 characters",0
LineOneMsg:     dc.b "Full line, one page               ",0
LineBothMsg:    dc.b "Full line, both pages             ",0
ColorOneMsg:    dc.b "Full line, any colors, one page   ",0
ColorBothMsg:   dc.b "Full line, any colors, both pages ",0
ListingMsg:     dc.b "Line of 40 and scroll, both pages ",0
ScreenOneMsg:   dc.b "Whole screen, one page            ",0
ScreenBothMsg:  dc.b "Whole screen, both pages          ",0
CharacterMsg:   dc.b "One typed character, both pages   ",0
KeyMsg:         dc.b "1-3: font, s: scroll, q: quit",13,10,0
LineBreakMsg:   dc.b 13,10
EmptyMsg:       dc.b 0
ListingMsgText: dc.b "57036  w- 2026-12-31 18:30  KERNEL.EXE",0

COLOR_NAME_LENGTH equ 3
ColorNames:     dc.b "BlkRedGrnBrnBluMagCyaGryDrkRd+Gr+Yl+Bl+Mg+Cy+Wht"

; Each ends with 0, and an empty one is the end
SampleText:
    dc.b "The quick brown fox jumps over the lazy dog. THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG.",0
    dc.b "West of House. You are standing in an open field west of a white house, with a "
    dc.b "boarded front door. There is a small mailbox here.",0
    dc.b "0123456789 O0 l1I B8 S5 Z2 (a+b)*c/d = {x[i]} <y> #$%&@ 'q' ", 34, "z", 34, " ~^|_\ ,.;:!?",0
    dc.b "SD0:> cat /games/readme.txt",0
    dc.b "for (i = 0; i < count; i++) { total += list[i]; }",0
    dc.b 0
    even

    bss
OldTimerVector: ds.l 1
Routine:        ds.l 1
FontReports:    ds.l 1                  ; Results of the current font
OldSr:          ds.w 1
Ticks:          ds.w 1
Repeats:        ds.w 1
TopRow:         ds.w 1                  ; Pixel row of the page at the top of the screen
ReportCount:    ds.w 1
FontNumber:     ds.w 1
FontHeight:     ds.w 1
CellBytes:      ds.w 1                  ; Bytes in a row of a character: 2 pixels each
Columns:        ds.w 1
TestAttributes: ds.w MAX_COLUMNS
ColorAttributes: ds.w 2*MAX_COLUMNS
NormalBytes:    ds.b MAX_FONT_ROWS*FONT_TABLE_STRIDE
FontPixels:     ds.b MAX_FONT_ROWS*FONT_TABLE_STRIDE
ColorLeft:      ds.b ATTRIBUTES*PIXEL_PATTERNS
ColorRight:     ds.b ATTRIBUTES*PIXEL_PATTERNS
TestLine:       ds.b MAX_COLUMNS
ColorText:      ds.b MAX_COLUMNS
ListingText:    ds.b MAX_COLUMNS
LineBuffer:     ds.b MAX_COLUMNS
ReportLine:     ds.b MAX_COLUMNS
Reports:        ds.b FONTS*REPORTS_SIZE
Measured:       ds.b FONTS
ControlShadow:  ds.b 1
    even
