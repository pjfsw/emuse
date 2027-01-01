#ifndef CELLS_H
#define CELLS_H

#include "types.h"

#define CELL_LEVELS 16          // Of red, green and blue

/*
 * The best way to show a color as a character, by the level of its red,
 * green and blue: cells[(((red * 16) + green) * 16) + blue]. The background
 * is in bits 15-12, the text color in bits 11-8, and the number of the
 * character in the low byte.
 */
extern const uint16_t cells[CELL_LEVELS * CELL_LEVELS * CELL_LEVELS];

extern const char cell_characters[];

// How much of its cell each character covers, in 64ths
extern const uint8_t cell_coverage[];

// The 16 colors, as light (see view.c)
extern const int16_t color_light[16][3];

#endif
