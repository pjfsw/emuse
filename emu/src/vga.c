#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "vga.h"

#define H_VISIBLE 640
#define H_TOTAL 800
#define V_VISIBLE 480
#define V_TOTAL 525

// A 320 pixel wide pixel covers 2x2 VGA pixels
#define PIXEL_SHIFT 1

// One channel nibble of a palette entry to 0..255, using only its low VGA_PALETTE_BITS
static uint32_t channelLevel(uint16_t nibble) {
    uint32_t maxLevel = (1 << VGA_PALETTE_BITS) - 1;
    return (nibble & maxLevel) * 255 / maxLevel;
}

// $0RGB to the RGBA8888 format of the SDL texture
static uint32_t paletteEntryToRgba(uint16_t entry) {
    return (channelLevel(entry >> 8) << 24) | (channelLevel(entry >> 4) << 16) | (channelLevel(entry) << 8) | 0xff;
}

static void setPaletteEntry(Vga *vga, int index, uint16_t entry) {
    vga->palette[index] = entry;
    vga->paletteRgba[index] = paletteEntryToRgba(entry);
}

void vgaInit(Vga *vga, SharedState *sharedState) {
    memset(vga, 0, sizeof(Vga));
    srand((unsigned)time(NULL));
    for (int i = 0; i < VGA_PAGE_SIZE; i++) {
        vga->vram[0][i] = rand() & 255;
        vga->vram[1][i] = rand() & 255;
    }
    // Like the VRAM, the palette RAM holds garbage at power on
    for (int i = 0; i < VGA_PALETTE_SIZE; i++) {
        setPaletteEntry(vga, i, rand() & 0x0fff);
    }
    vga->sharedState = sharedState;
    vga->activeWriteBuffer = vga->bufferA;
}

void vgaSetSoundSelectedFunc(Vga *vga, BooleanFunc soundSelectedFunc, void *soundSelectedUserdata) {
    vga->soundSelectedFunc = soundSelectedFunc;
    vga->soundSelectedUserdata = soundSelectedUserdata;
}

static bool isSoundSelected(Vga *vga) {
    return (vga->soundSelectedFunc != NULL) && vga->soundSelectedFunc(vga->soundSelectedUserdata);
}

static int displayPage(Vga *vga) {
    return (vga->control & VGA_CONTROL_PAGE) ? 0 : 1;
}

static int writePage(Vga *vga) {
    return (vga->control & VGA_CONTROL_PAGE) ? 1 : 0;
}

static uint8_t rasterCounter(Vga *vga) {
    return (vga->y >> 1) & VGA_RASTER_BITS;
}

// The byte of two 320 pixel wide pixels is fetched, and the mode selects the palette
// index from it, like the two '157 multiplexers on the card
static void renderPixel(Vga *vga) {
    uint32_t *output = &vga->activeWriteBuffer[vga->y * H_VISIBLE + vga->x];
    if (!(vga->paletteControl & VGA_PALETTE_CONTROL_DISPLAY)) {
        // The CPU has the palette RAM: its data bus is what reaches the DAC
        *output = paletteEntryToRgba(((uint16_t)vga->paletteRed << 8) | vga->writtenByte);
        return;
    }
    int pixel = ((vga->x >> PIXEL_SHIFT) + vga->scrollX) & VGA_SCROLL_X_MASK;
    int row = ((vga->y >> PIXEL_SHIFT) + vga->scrollY) & VGA_SCROLL_Y_MASK;
    uint8_t byte = vga->vram[displayPage(vga)][row * VGA_ROW_STRIDE + (pixel >> 1)];
    uint16_t index = ((vga->paletteControl >> VGA_PALETTE_CONTROL_SET_SHIFT) & VGA_PALETTE_CONTROL_SET_MASK) * VGA_PALETTE_SET_SIZE;
    if (vga->control & VGA_CONTROL_MODE_4BPP) {
        uint8_t nibble = (pixel & 1) ? (byte & 0x0f) : (byte >> 4);
        uint8_t bank = vga->paletteControl & VGA_PALETTE_CONTROL_BANK_MASK;
        index += (bank << 4) | nibble;
    } else {
        index += byte;
    }
    *output = vga->paletteRgba[index];
}

// The IRQ flip-flop is set when the comparator output goes active, and cleared by VGA_REG_IRQ_ACK
static void updateRasterIrq(Vga *vga) {
    bool matched = (rasterCounter(vga) == vga->irqRow);
    if (matched && !vga->irqRowMatched) {
        vga->isInterrupt = true;
    }
    vga->irqRowMatched = matched;
}

static void tick(Vga *vga) {
    if ((vga->x < H_VISIBLE) && (vga->y < V_VISIBLE)) {
        renderPixel(vga);
    }
    vga->x++;
    if (vga->x >= H_TOTAL) {
        vga->x = 0;
        vga->y++;
        if (vga->y >= V_TOTAL) {
            vga->frameCount++;
            vga->y = 0;
            // Frame complete
            SDL_SetAtomicPointer((void **)&vga->sharedState->readyFramePtr, (void *)vga->activeWriteBuffer);

            // Swap PPU to the other buffer
            vga->activeWriteBuffer = (vga->activeWriteBuffer == vga->bufferA) ? vga->bufferB : vga->bufferA;
        }
        updateRasterIrq(vga);
    }
}

void vgaTicker(void *userdata, int ticks) {
    Vga *vga = (Vga*)userdata;
    for (int i = 0; i < ticks; i++) {
        tick(vga);
    }
}

void vgaWriteByte(void *userdata, uint32_t address, uint8_t byte) {
    Vga *vga = (Vga*)userdata;

    if (isSoundSelected(vga)) {
        return;
    }
    vga->writtenByte = byte;
    address = (address >> 1) & 0x1f;
    if (address == VGA_REG_DATA) {
        vga->vram[writePage(vga)][vga->nextAddress] = byte;
        vga->nextAddress++;
    } else if (address == VGA_REG_ADDR_HI) {
        vga->nextAddress = (vga->nextAddress & (uint16_t)0x00ff) | ((uint16_t)byte)<<8;
    } else if (address == VGA_REG_ADDR_LO) {
        vga->nextAddress = (vga->nextAddress & (uint16_t)0xff00) | (uint16_t)byte;
    } else if (address == VGA_REG_CONTROL) {
        vga->control = byte;
    } else if (address == VGA_REG_IRQ_ROW) {
        vga->irqRow = byte;
    } else if (address == VGA_REG_INPUT_ROW) {
        vga->inputRow = byte;
    } else if (address == VGA_REG_IRQ_ACK) {
        vga->isInterrupt = false;
    } else if (address == VGA_REG_SCROLL_X_LO) {
        vga->scrollX = (vga->scrollX & 0x100) | byte;
    } else if (address == VGA_REG_SCROLL_X_HI) {
        vga->scrollX = (vga->scrollX & 0x0ff) | ((uint16_t)(byte & 1) << 8);
    } else if (address == VGA_REG_SCROLL_Y) {
        vga->scrollY = byte;
    } else if (address == VGA_REG_IRQ_ENABLE) {
        vga->irqEnable = byte & (VGA_IRQ_ENABLE_INTENA | VGA_IRQ_ENABLE_EXTENA);
    } else if (address == VGA_REG_PALETTE_CONTROL) {
        vga->paletteControl = byte;
    } else if (address == VGA_REG_PALETTE_RED) {
        vga->paletteRed = byte & 0x0f;
    } else if (address == VGA_REG_PALETTE_DATA) {
        // $GB, stored together with the red in VGA_REG_PALETTE_RED
        if (!(vga->paletteControl & VGA_PALETTE_CONTROL_DISPLAY)) {
            setPaletteEntry(vga, vga->nextAddress % VGA_PALETTE_SIZE, ((uint16_t)vga->paletteRed << 8) | byte);
        }
        vga->nextAddress++;
    }
}

void vgaWriteWord(void *userdata, uint32_t address, uint16_t word) {
    vgaWriteByte(userdata, (address&0xFFFFFFFE)+1, word & 0xff);
}

bool vgaIsInterrupt(void *userdata) {
    Vga *vga = (Vga*)userdata;
    return vga->isInterrupt && (vga->irqEnable & VGA_IRQ_ENABLE_INTENA);
}

static bool inputLevel(Vga *vga, bool active) {
    // Nothing drives the inputs of the sound card
    if (isSoundSelected(vga)) {
        active = false;
    }
    return active ? VGA_INPUT_ACTIVE_LEVEL : !VGA_INPUT_ACTIVE_LEVEL;
}

bool vgaGetGfxInput0(void *userdata) {
    Vga *vga = (Vga*)userdata;
    return inputLevel(vga, vga->isInterrupt);
}

bool vgaGetGfxInput1(void *userdata) {
    Vga *vga = (Vga*)userdata;
    return inputLevel(vga, rasterCounter(vga) == vga->inputRow);
}

uint32_t vgaGetFrameCount(Vga *vga) {
    return vga->frameCount;
}

int vgaGetWidth(Vga *vga) {
    return H_VISIBLE;
}

int vgaGetHeight(Vga *vga) {
    return V_VISIBLE;
}
