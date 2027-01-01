#include "line_editor.h"
#include "keys.h"

#include "types.h"
#include "syscall.h"
#include "stdio.h"
#include "string.h"

static void write_bytes(const char *bytes, int count) {
    if (count > 0) {
        syswrite(STDOUT, bytes, count);
    }
}

/* Move the cursor on the screen count places left */
static void move_left(int count) {
    if (count > 0) {
        printf("\x1b[%dD", count);
    }
}

/*
 * Write the line from the cursor to its end, then spaces over what was
 * there before (after a deletion), and move the cursor back to where it
 * was: the screen shows the line as it is now.
 */
static void redraw_from_cursor(const char *line, int length, int cursor, int spaces) {
    write_bytes(&line[cursor], length - cursor);
    for (int i = 0; i < spaces; i++) {
        putchar(' ');
    }
    move_left((length - cursor) + spaces);
}

static void swap_lines(char *line, char *previous, int size) {
    for (int i = 0; i < size; i++) {
        char character = line[i];
        line[i] = previous[i];
        previous[i] = character;
    }
}

bool read_line(char *line, char *previous, int size) {
    int length = 0;             // Characters in the line
    int cursor = 0;             // Where the next character goes, 0..length
    bool on_previous = false;   // Up was pressed: line and previous are swapped
    bool is_entered = true;     // Until Ctrl-C
    while (true) {
        line[length] = '\0';   // Always a string, for swap_lines
        int key = read_key(WAIT_FOREVER);
        if (key == KEY_ENTER) {
            putchar('\n');
            break;
        }
        if (key == KEY_CONTROL_C) {
            write_bytes("^C\n", 3);
            length = 0;
            is_entered = false;
            break;
        }
        if ((key >= ' ') && (key < KEY_RUBOUT)) {
            if (length < (size - 1)) {
                for (int i = length; i > cursor; i--) {
                    line[i] = line[i - 1];      // Make room at the cursor
                }
                line[cursor] = (char)key;
                length++;
                cursor++;
                write_bytes(&line[cursor - 1], 1);
                redraw_from_cursor(line, length, cursor, 0);
            }
        } else if ((key == KEY_BACKSPACE) || (key == KEY_RUBOUT)) {
            if (cursor > 0) {
                for (int i = cursor; i < length; i++) {
                    line[i - 1] = line[i];
                }
                length--;
                cursor--;
                move_left(1);
                redraw_from_cursor(line, length, cursor, 1);
            }
        } else if (key == KEY_DELETE) {
            if (cursor < length) {
                for (int i = cursor + 1; i < length; i++) {
                    line[i - 1] = line[i];
                }
                length--;
                redraw_from_cursor(line, length, cursor, 1);
            }
        } else if (key == KEY_LEFT) {
            if (cursor > 0) {
                cursor--;
                move_left(1);
            }
        } else if (key == KEY_RIGHT) {
            if (cursor < length) {
                write_bytes(&line[cursor], 1);  // Moves the cursor over it
                cursor++;
            }
        } else if ((key == KEY_HOME) || (key == KEY_CONTROL_A)) {
            move_left(cursor);
            cursor = 0;
        } else if ((key == KEY_END) || (key == KEY_CONTROL_E)) {
            write_bytes(&line[cursor], length - cursor);
            cursor = length;
        } else if (((key == KEY_UP) && !on_previous && (previous != NULL) && (previous[0] != '\0')) ||
                   ((key == KEY_DOWN) && on_previous)) {
            swap_lines(line, previous, size);
            on_previous = !on_previous;
            int old_length = length;
            length = strlen(line);
            move_left(cursor);
            write_bytes(line, length);
            cursor = length;
            redraw_from_cursor(line, length, cursor, old_length - length);
        }
    }
    if (on_previous && (length == 0)) {
        swap_lines(line, previous, size);       // Thrown away: Up shows the same line next time
    }
    line[length] = '\0';
    return is_entered;
}
