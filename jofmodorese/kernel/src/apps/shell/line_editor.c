#include "line_editor.h"

#include "types.h"
#include "syscall.h"
#include "stdio.h"
#include "string.h"

// Keys as they come from the terminal
#define KEY_CONTROL_A   1
#define KEY_CONTROL_C   3
#define KEY_CONTROL_E   5
#define KEY_BACKSPACE   8
#define KEY_ENTER       '\n'        // The console reads Enter as '\n'
#define KEY_ESCAPE      27
#define KEY_RUBOUT      127         // What most terminals send for Backspace

// Keys sent as escape sequences: ESC [ C, ESC [ 3 ~, ... After decoding
#define KEY_LEFT        0x100
#define KEY_RIGHT       0x101
#define KEY_HOME        0x102
#define KEY_END         0x103
#define KEY_DELETE      0x104
#define KEY_UP          0x105
#define KEY_DOWN        0x106
#define KEY_UNKNOWN     0x1FF

/*
 * The next key. Escape sequences (ESC [ or ESC O, an optional number and
 * a final character) are decoded into one KEY_ code.
 */
static int read_key(void) {
    int key = getchar();
    if (key != KEY_ESCAPE) {
        return key;
    }
    key = getchar();
    if ((key != '[') && (key != 'O')) {
        return KEY_UNKNOWN;
    }
    int number = 0;
    while (((key = getchar()) >= '0') && (key <= '9')) {
        number = (number * 10) + (key - '0');
    }
    switch (key) {
    case 'A':
        return KEY_UP;
    case 'B':
        return KEY_DOWN;
    case 'C':
        return KEY_RIGHT;
    case 'D':
        return KEY_LEFT;
    case 'H':
        return KEY_HOME;
    case 'F':
        return KEY_END;
    case '~':
        // VT220 style: ESC [ 1 ~ is Home, and so on
        if ((number == 1) || (number == 7)) {
            return KEY_HOME;
        }
        if ((number == 4) || (number == 8)) {
            return KEY_END;
        }
        if (number == 3) {
            return KEY_DELETE;
        }
        return KEY_UNKNOWN;
    default:
        return KEY_UNKNOWN;     // F-keys...: not used (yet)
    }
}

static void write_bytes(const char *bytes, int count) {
    if (count > 0) {
        syswrite(STDOUT, bytes, count);
    }
}

/* Move the cursor on the screen count places left: ESC [ count D */
static void move_left(int count) {
    if (count <= 0) {
        return;
    }
    char sequence[8];
    int length = 0;
    sequence[length++] = KEY_ESCAPE;
    sequence[length++] = '[';
    if (count >= 10) {
        sequence[length++] = '0' + ((count / 10) % 10);
    }
    sequence[length++] = '0' + (count % 10);
    sequence[length++] = 'D';
    write_bytes(sequence, length);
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

void read_line(char *line, char *previous, int size) {
    int length = 0;             // Characters in the line
    int cursor = 0;             // Where the next character goes, 0..length
    bool on_previous = false;   // Up was pressed: line and previous are swapped
    while (true) {
        line[length] = '\0';   // Always a string, for swap_lines
        int key = read_key();
        if (key == KEY_ENTER) {
            putchar('\n');
            break;
        }
        if (key == KEY_CONTROL_C) {
            write_bytes("^C\n", 3);
            length = 0;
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
}
