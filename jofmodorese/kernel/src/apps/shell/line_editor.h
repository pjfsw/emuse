#ifndef _SHELL_LINE_EDITOR_H
#define _SHELL_LINE_EDITOR_H

/*
 * Read a line from the console into line (size bytes, with the
 * terminator), echoing as it is typed, with the cursor movable inside it:
 *
 *   Left, Right         move the cursor
 *   Home, End           to the start or the end (also Ctrl-A, Ctrl-E)
 *   Backspace, Delete   delete left of or under the cursor
 *   Enter               the line is done
 *   Ctrl-C              throw the line away: line is ""
 *
 * Other keys and escape sequences are ignored, as are characters that
 * do not fit.
 */
void read_line(char *line, int size);

#endif
