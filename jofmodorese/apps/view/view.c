#include <keys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <terminal.h>
#include "bitmap.h"
#include "cells.h"

// Shows a BMP picture as characters in 16 colors. Each character cell gets
// the average color of its part of the picture. cells.c has the character
// and the two colors that come closest to it, and the difference that is left
// is passed on to the cells around it: Floyd-Steinberg dithering.
//
// Colors are added and mixed as light. The numbers in a picture are close to
// the square root of that, so black and white in equal parts is not 128.

#define CELL_HEIGHT     2       // A character is about twice as high as it is wide
#define SAMPLES         3       // Pixels to look at across and down each cell, at least. More are skipped in large pictures
#define MOST_LIGHT      1016    // 255 * 255 / 64
#define LEVEL_STEP      8       // Light per entry in levels

// The light in one cell: first the sum of its pixels, then the average
typedef struct {
    int light[3];               // Red, green and blue
    int count;                  // Pixels
} Cell;

typedef struct {
    Cell *cells;                // Row by row
    int rows;
    int columns;
} Grid;

static int16_t light_of[256];                       // The light for a number in the picture
static uint8_t levels[(MOST_LIGHT / LEVEL_STEP) + 1];   // And back, in the steps of the table in cells.c

static void make_tables(void) {
    for (int i = 0; i < 256; i++) {
        light_of[i] = (int16_t)((i * i) / 64);
    }
    int number = 0;
    for (int i = 0; i <= (MOST_LIGHT / LEVEL_STEP); i++) {
        while ((number < 255) && (light_of[number + 1] <= (i * LEVEL_STEP))) {
            number++;
        }
        levels[i] = (uint8_t)((number * CELL_LEVELS) / 256);
    }
}

/* As many rows and columns as fit on the screen, but not more than there are pixels */
static void fit(Grid *grid, const Bitmap *bitmap) {
    grid->columns = (bitmap->width < terminal_columns()) ? bitmap->width : terminal_columns();
    grid->rows = (grid->columns * bitmap->height) / (bitmap->width * CELL_HEIGHT);
    if (grid->rows > terminal_rows()) {
        grid->rows = terminal_rows();
        grid->columns = (grid->rows * CELL_HEIGHT * bitmap->width) / bitmap->height;
    }
    if (grid->rows == 0) {
        grid->rows = 1;
    }
    if (grid->columns == 0) {
        grid->columns = 1;
    }
}

/* Add the pixels of one row of the picture to the cells of a row */
static void add_row(Cell *cell, int columns, const uint8_t *pixels, int width, int step) {
    const Cell *end = &cell[columns];
    int advance = columns * step;       // Per pixel, in parts of a cell: width of them are a whole one
    int place = 0;
    while (cell < end) {
        // In local variables: this is done for every pixel, and memory is slow
        int red = 0;
        int green = 0;
        int blue = 0;
        int count = 0;
        for (; place < width; place += advance) {
            red += light_of[*pixels++];
            green += light_of[*pixels++];
            blue += light_of[*pixels++];
            count++;
        }
        place -= width;
        cell->light[0] += red;
        cell->light[1] += green;
        cell->light[2] += blue;
        cell->count += count;
        cell++;
    }
}

/* Read the picture into the grid, with a bar at the bottom of the screen. Returns false if it can not be read */
static bool read_picture(Grid *grid, Bitmap *bitmap) {
    int column_step = bitmap->width / (grid->columns * SAMPLES);
    int row_step = bitmap->height / (grid->rows * SAMPLES);
    column_step = (column_step > 0) ? column_step : 1;
    row_step = (row_step > 0) ? row_step : 1;
    uint8_t *pixels = malloc(((bitmap->width / column_step) + 1) * 3);
    if (pixels == NULL) {
        return false;
    }
    bool is_read = true;
    for (int index = 0; index < bitmap->height; index += row_step) {
        int row = bitmap_read_row(bitmap, index, column_step, pixels);
        if (row < 0) {
            is_read = false;
            break;
        }
        int grid_row = (row * grid->rows) / bitmap->height;
        add_row(&grid->cells[grid_row * grid->columns], grid->columns, pixels, bitmap->width, column_step);
        terminal_fill(terminal_rows() - 1, 0, (index * terminal_columns()) / bitmap->height, '#');
        terminal_update();
    }
    free(pixels);
    return is_read;
}

static void make_averages(Grid *grid) {
    Cell *cell = grid->cells;
    for (int i = grid->rows * grid->columns; i > 0; i--, cell++) {
        for (int k = 0; (k < 3) && (cell->count > 0); k++) {
            cell->light[k] /= cell->count;
        }
    }
}

/* Draw the cell at row and column of the grid, and pass on the difference from its real color */
static void draw_cell(Grid *grid, int row, int column, int top, int left) {
    Cell *cell = &grid->cells[(row * grid->columns) + column];
    int place = 0;              // In the table
    for (int k = 0; k < 3; k++) {
        int light = cell->light[k];
        light = (light < 0) ? 0 : light;
        light = (light > MOST_LIGHT) ? MOST_LIGHT : light;
        cell->light[k] = light;
        place = (place * CELL_LEVELS) + levels[light / LEVEL_STEP];
    }
    int shown = cells[place];
    int background = shown >> 12;
    int foreground = (shown >> 8) & 0x0f;
    int character = shown & 0xff;
    terminal_set_color(foreground, background);
    terminal_put(top + row, left + column, cell_characters[character]);

    bool is_last_row = (row == (grid->rows - 1));
    for (int k = 0; k < 3; k++) {
        int light = color_light[background][k];
        light += ((color_light[foreground][k] - light) * cell_coverage[character]) >> 6;
        int part = (cell->light[k] - light) >> 4;
        if (column < (grid->columns - 1)) {
            cell[1].light[k] += part * 7;
        }
        if (!is_last_row) {
            Cell *below = &cell[grid->columns];
            below->light[k] += part * 5;
            if (column > 0) {
                below[-1].light[k] += part * 3;
            }
            if (column < (grid->columns - 1)) {
                below[1].light[k] += part;
            }
        }
    }
}

static void draw_picture(Grid *grid) {
    int top = (terminal_rows() - grid->rows) / 2;
    int left = (terminal_columns() - grid->columns) / 2;
    terminal_clear();
    for (int row = 0; row < grid->rows; row++) {
        for (int column = 0; column < grid->columns; column++) {
            draw_cell(grid, row, column, top, left);
        }
        terminal_update();
    }
}

/* Show the picture until a key is pressed. Returns NULL, or the reason if it can not be shown */
static const char *show(Bitmap *bitmap) {
    Grid grid;
    if (!terminal_open()) {
        return "not enough memory";
    }
    fit(&grid, bitmap);
    const char *reason = NULL;
    grid.cells = calloc(grid.rows * grid.columns, sizeof(Cell));
    if (grid.cells == NULL) {
        reason = "not enough memory";
    } else if (!read_picture(&grid, bitmap)) {
        reason = "can not be read";
    } else {
        make_averages(&grid);
        draw_picture(&grid);
        read_key(WAIT_FOREVER);
    }
    terminal_close();
    free(grid.cells);
    return reason;
}

int main(int argc, char *argv[]) {
    static Bitmap bitmap;
    if (argc != 2) {
        printf("Usage: view <picture.bmp>\n");
        return 1;
    }
    const char *reason = bitmap_open(&bitmap, argv[1]);
    if (reason == NULL) {
        make_tables();
        reason = show(&bitmap);
        bitmap_close(&bitmap);
    }
    if (reason != NULL) {
        printf("%s: %s\n", argv[1], reason);
        return 1;
    }
    return 0;
}
