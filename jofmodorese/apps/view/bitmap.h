#ifndef BITMAP_H
#define BITMAP_H

#include <stdbool.h>
#include "types.h"

// An open BMP file. It is read a row at a time: the whole picture can be larger than the memory
typedef struct {
    int fd;
    int width;
    int height;
    int bits;                   // Per pixel
    bool is_top_down;           // Most files have the bottom row first
    int data;                   // Where the rows start in the file
    int row_size;               // In bytes, in the file
    uint8_t *row;               // The last one read
    uint8_t palette[256][3];    // Red, green and blue, for up to 8 bits per pixel
} Bitmap;

/* Open the BMP file at path. Returns NULL, or the reason if it can not be shown */
const char *bitmap_open(Bitmap *bitmap, const char *path);

void bitmap_close(Bitmap *bitmap);

/*
 * Read row number index of the file, and put every step pixels of it in
 * pixels: red, green and blue, a byte each. Returns the row's place in the
 * picture, from the top, or -1 if it can not be read.
 */
int bitmap_read_row(Bitmap *bitmap, int index, int step, uint8_t *pixels);

#endif
