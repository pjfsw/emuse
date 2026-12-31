// screen: show the console on the graphics card too, with vga.device
//
//   screen on       with the default font
//   screen 6x8      with the font FONTS:6x8.font
//   screen off
//
// It loads the driver when it is needed, and unloads it with off.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "syscall.h"
#include "driver.h"
#include "vga_device.h"

#define DEFAULT_FONT    "6x10"
#define PATH_LENGTH     64
#define MAX_FONT_SIZE   4096        // Much larger than any font

/*
 * Read FONTS:<name>.font. Returns NULL, with a message, if there is none
 * or it is not a font.
 */
static VgaFont *read_font(const char *name) {
    char path[PATH_LENGTH];
    snprintf(path, sizeof(path), "FONTS:%s.font", name);
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        perror(path);
        return NULL;
    }
    VgaFont *font = malloc(MAX_FONT_SIZE);
    if (font == NULL) {
        perror("screen");
        fclose(file);
        return NULL;
    }
    size_t size = fread(font, 1, MAX_FONT_SIZE, file);
    fclose(file);
    if ((size < sizeof(VgaFont)) || (size != (sizeof(VgaFont) + (VGA_FONT_CHARACTERS * font->height)))) {
        printf("%s: not a font\n", path);
        free(font);
        return NULL;
    }
    return font;
}

/* Give the driver the font, and load it first if it is not there. Returns 0 or a negative error code */
static int show(VgaFont *font) {
    int result = syscontroldevice(VGA_DEVICE, VGA_SET_FONT, font);
    if (result != -ENXIO) {
        return result;
    }
    result = sysloaddevice(VGA_DEVICE);
    if (result < 0) {
        return result;
    }
    result = syscontroldevice(VGA_DEVICE, VGA_SET_FONT, font);
    if (result < 0) {
        sysunloaddevice(VGA_DEVICE);        // Loaded for nothing
    }
    return result;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: screen <on|off|font>\n");
        printf("  on    with the font " DEFAULT_FONT "\n");
        printf("  font  one in FONTS: without .font, such as 4x10\n");
        return 1;
    }
    int result;
    if (strcmp(argv[1], "off") == 0) {
        result = sysunloaddevice(VGA_DEVICE);
        if (result == -ENXIO) {
            result = 0;                     // It is off already
        }
    } else {
        VgaFont *font = read_font((strcmp(argv[1], "on") == 0) ? DEFAULT_FONT : argv[1]);
        if (font == NULL) {
            return 1;
        }
        result = show(font);
        free(font);
    }
    if (result < 0) {
        printf(VGA_DEVICE ": %s\n", strerror(-result));
        return 1;
    }
    return 0;
}
