#ifndef _LINE_EDITOR_H
#define _LINE_EDITOR_H

#include <stdbool.h>

/*
 * Read a line from the console into line (size bytes, with the
 * terminator), echoing as it is typed, with the cursor movable inside it:
 *
 *   Left, Right         move the cursor
 *   Home, End           to the start or the end (also Ctrl-A, Ctrl-E)
 *   Backspace, Delete   delete left of or under the cursor
 *   Up, Down            to the previous line, and back to this one
 *   Enter               the line is done
 *   Ctrl-C              throw the line away: line is ""
 *
 * Other keys and escape sequences are ignored, as are characters that
 * do not fit.
 *
 * previous (also size bytes) is the line that Up shows, or NULL for none.
 * It is used while editing: the caller puts the line there afterwards, if
 * it is to be the previous one next time.
 *
 * Returns true, or false after Ctrl-C.
 */
bool read_line(char *line, char *previous, int size);

#endif
