#pragma once

#include <stdbool.h>
#include "booleanfunc.h"
#include "sharedstate.h"

#define VGA_WIDTH 640
#define VGA_HEIGHT 480

// Two modes, both 160 bytes per row in row order: address = y << 8 | byte column
//   160x240, 8 bits per pixel, a byte is a palette index
//   320x240, 4 bits per pixel, the high nibble is the left pixel
#define VGA_ROWS 240
#define VGA_ROW_STRIDE 256
#define VGA_PAGE_SIZE 0x10000

// The card design is not final: registers and bits here may still change, and must then
// change in jofmodorese/include/hardware.i too

// Palette RAM: 4 sets of 256 entries of $0RGB, of which the low VGA_PALETTE_BITS of each
// nibble are used
#define VGA_PALETTE_SIZE 1024
#define VGA_PALETTE_SET_SIZE 256
#define VGA_PALETTE_BITS 3

// Registers, decoded as (address >> 1) & 0x1f
#define VGA_REG_DATA 0
#define VGA_REG_ADDR_HI 1
#define VGA_REG_ADDR_LO 2
#define VGA_REG_CONTROL 3
#define VGA_REG_IRQ_ROW 4
#define VGA_REG_INPUT_ROW 5
#define VGA_REG_IRQ_ACK 6
#define VGA_REG_PALETTE_RED 7
#define VGA_REG_PALETTE_DATA 8
#define VGA_REG_SCROLL_X_LO 9
#define VGA_REG_SCROLL_X_HI 10
#define VGA_REG_SCROLL_Y 11
#define VGA_REG_IRQ_ENABLE 12
#define VGA_REG_PALETTE_CONTROL 13

// Control register
//   bit 0:    page, 0 = display page 1 and write page 0, 1 = the opposite
//   bit 1:    mode, 0 = 160x240 8 bits per pixel, 1 = 320x240 4 bits per pixel
#define VGA_CONTROL_PAGE 0x01
#define VGA_CONTROL_MODE_4BPP 0x02

// Palette control register
//   bits 3-0: palette bank, the high nibble of the palette index in the 4 bit mode
//   bits 5-4: palette set
//   bit 7:    1 = the display reads the palette RAM, 0 = the CPU can write to it
// The CPU writes to the palette RAM at the VRAM address (low 10 bits), which then increments
#define VGA_PALETTE_CONTROL_BANK_MASK 0x0f
#define VGA_PALETTE_CONTROL_SET_SHIFT 4
#define VGA_PALETTE_CONTROL_SET_MASK 0x03
#define VGA_PALETTE_CONTROL_DISPLAY 0x80

// IRQ enable register: gates the IRQ output (in the PLD on the card), the raster IRQ
// flip-flop is set even when disabled. Not cleared by a CPU reset: the reset line is not
// on the port
//   bit 0:    INTENA, the raster IRQ
//   bit 1:    EXTENA, the IRQ of a cascaded sound card (not emulated)
#define VGA_IRQ_ENABLE_INTENA 0x01
#define VGA_IRQ_ENABLE_EXTENA 0x02

// Scrolling: the picture starts SCROLL_X pixels (320 wide pixels, 0..511) and SCROLL_Y rows
// (0..255) into the page, and wraps around at 512 pixels (256 bytes) and 256 rows
#define VGA_SCROLL_X_MASK 0x1ff
#define VGA_SCROLL_Y_MASK 0xff

// The raster counter counts scanline pairs, 0..262, so rows 0..239 are the visible pixel
// rows. Only its low 8 bits are compared with VGA_REG_IRQ_ROW and VGA_REG_INPUT_ROW,
// so rows 0..6 also match at 256..262
#define VGA_RASTER_BITS 0xff

// The port is shared with a cascaded sound card (not emulated). GFX_MODE of the SBC selects
// which of them gets the writes, and drives the inputs, all active low:
//             graphics                                          sound
//   GFXIN0    raster IRQ flip-flop (also when disabled)         IRQ of the sound card
//   GFXIN1    raster counter matches VGA_REG_INPUT_ROW          input of the sound card
#define VGA_INPUT_ACTIVE_LEVEL 0

typedef struct {
    // --- Emulator Video State ---
    uint8_t vram[2][VGA_PAGE_SIZE];
    uint16_t palette[VGA_PALETTE_SIZE];
    uint32_t paletteRgba[VGA_PALETTE_SIZE];
    uint32_t bufferA[VGA_WIDTH * VGA_HEIGHT];
    uint32_t bufferB[VGA_WIDTH * VGA_HEIGHT];
    uint32_t *activeWriteBuffer;
    int x;
    int y;
    SharedState *sharedState;
    uint32_t frameCount;
    uint16_t nextAddress;
    uint8_t paletteRed;
    uint8_t paletteControl;
    uint8_t writtenByte;
    uint8_t control;
    uint16_t scrollX;
    uint8_t scrollY;
    uint8_t irqRow;
    uint8_t irqEnable;
    uint8_t inputRow;
    bool irqRowMatched;
    bool isInterrupt;
    BooleanFunc soundSelectedFunc;
    void *soundSelectedUserdata;
} Vga;

void vgaInit(Vga *vga, SharedState *sharedState);

void vgaSetSoundSelectedFunc(Vga *vga, BooleanFunc soundSelectedFunc, void *soundSelectedUserdata);

uint32_t vgaGetFrameCount(Vga *vga);

int vgaGetWidth(Vga *vga);

int vgaGetHeight(Vga *vga);

void vgaTicker(void *userdata, int ticks);

void vgaWriteByte(void *userdata, uint32_t address, uint8_t byte);

void vgaWriteWord(void *userdata, uint32_t address, uint16_t word);

bool vgaIsInterrupt(void *userdata);

bool vgaGetGfxInput0(void *userdata);

bool vgaGetGfxInput1(void *userdata);
