#ifndef _VGA_DEVICE_H
#define _VGA_DEVICE_H

#include <stdint.h>

/*
 * The messages of vga.device (syscontroldevice), the driver for the
 * graphics card as a text screen. While it is on, it shows what is written
 * to the console, and passes it on to the device before, the serial port.
 */
#define VGA_DEVICE "vga.device"

/*
 * Show the screen with a font, data is a VgaFont. The first time it turns
 * the screen on, after that it is cleared. The font is copied. Returns 0,
 * -EINVAL if it can not draw a font of that size, -ENOMEM, or -EBUSY if
 * another driver has overridden the console on top of this one.
 */
#define VGA_SET_FONT 1

/* A font, also as it is in its file ("FONTS:6x10.font") */
typedef struct {
    uint16_t width;             // In pixels: 4 or 6
    uint16_t height;
    uint8_t rows[];             // For each of the characters 32-126, height bytes: bit 7 is the left pixel
} VgaFont;

#define VGA_FONT_FIRST      32
#define VGA_FONT_LAST       126
#define VGA_FONT_CHARACTERS (VGA_FONT_LAST - VGA_FONT_FIRST + 1)

#endif
