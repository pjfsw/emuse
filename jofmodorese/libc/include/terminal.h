#ifndef _TERMINAL_H
#define _TERMINAL_H

#include <stdbool.h>

/*
 * Full screen programs on the console: a table of characters with colors.
 * Drawing only changes the table. terminal_update then sends what is
 * different from what is on the screen already.
 *
 * Works on any terminal that knows the usual ANSI codes, and asks it how
 * large it is. Rows and columns start at 0 in the top left corner.
 *
 * Not a part of the libc in every program: add libc/src/terminal.c to the
 * sources of the programs that use it.
 */

// Add COLOR_BRIGHT for the bright variant
#define COLOR_BLACK     0
#define COLOR_RED       1
#define COLOR_GREEN     2
#define COLOR_YELLOW    3           // Brown on the graphics card, yellow when bright
#define COLOR_BLUE      4
#define COLOR_MAGENTA   5
#define COLOR_CYAN      6
#define COLOR_WHITE     7           // Light gray, white when bright
#define COLOR_BRIGHT    8

/* Take over the screen, and clear it. Returns false if there is no memory */
bool terminal_open(void);

/* Give the screen back. Always do this before the program ends */
void terminal_close(void);

int terminal_rows(void);
int terminal_columns(void);

/* The colors of what is drawn from now on. White on black at first */
void terminal_set_color(int foreground, int background);

/* Clear the table */
void terminal_clear(void);

/* Draw one character. Nothing happens outside of the screen */
void terminal_put(int row, int column, char character);

/* Draw text, as much of it as there is room for on the row */
void terminal_print(int row, int column, const char *text);

/* Draw the same character count times */
void terminal_fill(int row, int column, int count, char character);

/*
 * Move what is in the rows from first_row up to and including last_row: up
 * count rows, or down if count is negative. The rows that become free are
 * cleared. The terminal moves them itself, which is much faster than to
 * draw them again.
 */
void terminal_scroll(int first_row, int last_row, int count);

/* Show the cursor in a place, or hide it again. Hidden at first */
void terminal_show_cursor(int row, int column);
void terminal_hide_cursor(void);

/* Make the screen look like the table. Keys are read with read_key (keys.h) */
void terminal_update(void);

/* The same, but all of it, if something else has written on the screen */
void terminal_redraw(void);

#endif
