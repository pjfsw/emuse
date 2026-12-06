#include <stdlib.h>
#include <stdint.h>
#include <time.h>

#include "vga.h"
#include "font.h"
#include <stdio.h>

#define H_VISIBLE 640
#define H_PITCH 1024
#define H_TOTAL 800
#define V_VISIBLE 480
#define V_TOTAL 525
#define VGA_HDIV 1
#define VGA_VDIV 1

// Attribute byte: [7] font select (512 chars), [6:4] background, [3:0] foreground.
// Palette is the PC text palette, which is exactly representable with 2-2-2 bit RGB output.
static const uint32_t vgaPalette[16] = {
    0x000000FF, // 0  Black
    0xAA0000FF, // 1  Red
    0x00AA00FF, // 2  Green
    0xAA5500FF, // 3  Brown
    0x0000AAFF, // 4  Blue
    0xAA00AAFF, // 5  Magenta
    0x00AAAAFF, // 6  Cyan
    0xAAAAAAFF, // 7  Light gray
    0x555555FF, // 8  Dark gray
    0xFF5555FF, // 9  Bright red
    0x55FF55FF, // A  Bright green
    0xFFFF55FF, // B  Yellow
    0x5555FFFF, // C  Bright blue
    0xFF55FFFF, // D  Bright magenta
    0x55FFFFFF, // E  Bright cyan
    0xFFFFFFFF  // F  White
};

/*static const unsigned char packed_font_data[] = {
    #embed "IBM_VGA_8x16.bin"
};*/

/*uint16_t expand1bpp(uint8_t data, uint8_t color0, uint8_t color1)
{
    uint16_t result = 0;

    color0 &= 3;
    color1 &= 3;

    for (int i = 0; i < 8; i++) {
        result <<= 2;

        if (data & 0x80)
            result |= color1;
        else
            result |= color0;

        data <<= 1;
    }

    return result;
}
*/
void vgaInit(Vga *vga, SharedState *sharedState) {
    memset(vga, 0, sizeof(Vga));
    srand((unsigned)time(NULL));
    for (int i = 0; i < sizeof(vga->vram); i++) {
        vga->vram[i] = rand() & 255;
        vga->cram[i] = rand() & 255;
    }
    // Preload the 8x16 font at $F000 (font bank 15), where the BIOS puts its font
    memcpy(&vga->vram[0xF000], fontGlyphData(), 4096);
    vga->fontBank = 0x0f;
    vga->sharedState = sharedState;
    vga->activeWriteBuffer = vga->bufferA;
    vga->pollutionTimer = 0;
}

/*static uint32_t rgbmToRgb32(uint32_t rgbm) {
    uint32_t m = rgbm & 1;              // xxxxxxxM
    uint32_t b = (rgbm & 6) | m;        // xxxxxBBx
    uint32_t g = (rgbm>>3) & 7;         // xxGGGxxx
    uint32_t r = ((rgbm>>5) & 6) | m;   // RRxxxxxx
    return ((r*255/7)<<24)|((g*255/7)<<16)|((b*255/7)<<8)|0xff;
}*/

static void renderPixel(Vga *vga) {
    int currentPixel = vga->y * H_VISIBLE + vga->x;
    uint8_t colorIdx = (vga->shiftByte & 0x80) >> 7;
    vga->shiftByte <<= 1;
    uint32_t color = vgaPalette[colorIdx ? (vga->color & 0xf) : ((vga->color >> 4) & 0x7)];
    vga->activeWriteBuffer[currentPixel] = color;
}

// Fetches run one character cell ahead of the pixel output; the shift register
// is loaded after the last pixel of a cell so the next glyph starts on the boundary.
static void fetch(Vga *vga) {
    int fetchX = vga->x + 8;
    int fetchY = vga->y;
    if (fetchX >= H_TOTAL) {
        fetchX -= H_TOTAL;
        if (++fetchY >= V_TOTAL) {
            fetchY = 0;
        }
    }
    if ((fetchX >= H_VISIBLE) || (fetchY >= V_VISIBLE)) {
        return;
    }
    int scaledY = (fetchY+(vga->yScroll<<1))&0x1ff;
    int scaledX = fetchX;
    int subPixel = 7 - (vga->x & 7);

    if (subPixel == 4) {
        if (vga->pollutionTimer > 0) {
            vga->charByte = vga->writtenByte;
            vga->attrByte = vga->writtenByte;
        } else {
            int baseOffset = 0x0000;
            int offset = baseOffset + ((scaledX >> 3) + ((scaledY >> 4) << 7));    
            vga->charByte = vga->vram[offset];
            vga->attrByte = vga->cram[offset];
        }            
    } else if (subPixel == 0) {
        vga->color = vga->attrByte;
        if (vga->pollutionTimer > 0) {
            vga->shiftByte = vga->writtenByte;
            vga->pollutionTimer--;
        } else {   
            int baseOffset = vga->fontBank * 4096;                                 
            int glyph = ((vga->attrByte >> 7) << 8) | vga->charByte;
            vga->shiftByte = vga->vram[((glyph<<4)+baseOffset + (scaledY & 15)) & 0xffff];
        }
    }
}

static void tick(Vga *vga) {
    if ((vga->x < H_VISIBLE) && (vga->y < V_VISIBLE)) {
        renderPixel(vga);
    }
    fetch(vga);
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

    address = (address >> 1) & 0x1f;
    if (address == VGA_REG_DATA) {
        vga->vram[vga->nextAddress] = byte;
        vga->cram[vga->nextAddress] = vga->writtenAttr;
        vga->nextAddress++;
        vga->writtenByte = byte;        
        vga->pollutionTimer = 2;
    } else if (address == VGA_REG_ADDR_HI) {
        vga->nextAddress = (vga->nextAddress & (uint16_t)0x00ff) | ((uint16_t)byte)<<8;
    } else if (address == VGA_REG_ADDR_LO) {
        vga->nextAddress = (vga->nextAddress & (uint16_t)0xff00) | (uint16_t)byte;
    } else if (address == VGA_REG_ATTR) {
        vga->writtenAttr = byte;
    } else if (address == VGA_YSCROLL) {
        vga->yScroll = byte;
    } else if (address == VGA_FONTBANK) {
        vga->fontBank = byte & 0x0f;
    }
}

void vgaWriteWord(void *userdata, uint32_t address, uint16_t word) {
    vgaWriteByte(userdata, (address&0xFFFFFFFE)+1, word & 0xff);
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
