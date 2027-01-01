#include "terminal.h"
#include "keys.h"

#include "types.h"
#include "stdlib.h"
#include "string.h"
#include "unistd.h"
#include "syscall.h"

#define DEFAULT_ROWS    24          // When the terminal does not answer
#define DEFAULT_COLUMNS 80
#define MAX_ROWS        60          // A larger window only gets a part used: it would cost memory and time
#define MAX_COLUMNS     132
#define ANSWER_TIMEOUT  300         // Milliseconds for the terminal to say how large it is
#define OUTPUT_SIZE     256
#define LONGEST_CODE    16          // Bytes
#define LONGEST_GAP     4           // Characters: a code to pass them is as long

// A character in the low byte, and its color in the high one: background in the high nibble
typedef uint16_t Cell;

#define NORMAL_COLOR    ((COLOR_BLACK << 4) | COLOR_WHITE)
#define BLANK           ((Cell)((NORMAL_COLOR << 8) | ' '))
#define UNKNOWN         (-1)
#define ONE_NUMBER      (-1)        // For send_code: there is no second number

// The part of a row that has been drawn in since the last update: only that is
// compared. From first up to, but not including, end. None if they are the same
typedef struct {
    uint8_t first;
    uint8_t end;
} Range;

typedef struct {
    int rows;
    int columns;
    Cell *wanted;                   // What the program has drawn, row by row
    Cell *shown;                    // What is on the screen
    Range changed[MAX_ROWS];
    int color;                      // Of what is drawn next
    bool is_cursor_shown;
    int cursor_row;
    int cursor_column;
    // The state of the terminal, UNKNOWN if it must be set first
    int row;                        // Where the next character goes
    int column;
    int terminal_color;
    bool is_terminal_cursor_on;
    int used;                       // In output
    char output[OUTPUT_SIZE];       // Sent in large pieces: each write costs time
} Terminal;

static Terminal terminal;

static void flush(void) {
    if (terminal.used > 0) {
        write(STDOUT, terminal.output, terminal.used);
        terminal.used = 0;
    }
}

static void send(const char *bytes, int count) {
    if ((terminal.used + count) > OUTPUT_SIZE) {
        flush();
    }
    memcpy(&terminal.output[terminal.used], bytes, count);
    terminal.used += count;
}

static void send_text(const char *text) {
    send(text, strlen(text));
}

/* Write the digits of number, and return where the next character goes */
static char *put_number(char *to, int number) {
    int rest = number / 10;
    if (rest != 0) {
        to = put_number(to, rest);
    }
    *to++ = (char)('0' + (number - (rest * 10)));
    return to;
}

/* Send ESC [ first ; second letter, or ESC [ first letter. Not with snprintf: that takes several times as long */
static void send_code(int first, int second, char letter) {
    char code[LONGEST_CODE];
    char *to = code;
    *to++ = KEY_ESCAPE;
    *to++ = '[';
    to = put_number(to, first);
    if (second != ONE_NUMBER) {
        *to++ = ';';
        to = put_number(to, second);
    }
    *to++ = letter;
    send(code, to - code);
}

/*
 * Read the answer to "where is the cursor": ESC [ row ; column R. Keys
 * that are pressed at the same time come before it, or even in the middle
 * of an arrow key: anything else is thrown away. Returns false if there is
 * no answer in time.
 */
static bool read_position(int *row, int *column) {
    unsigned int start = sysuptimemilliseconds();
    char expected = KEY_ESCAPE;     // The next part of the answer
    while (true) {
        int left = ANSWER_TIMEOUT - (int)(sysuptimemilliseconds() - start);
        if (left <= 0) {
            return false;
        }
        int c = read_character(left);
        if (c == KEY_ESCAPE) {
            expected = '[';
            *row = 0;
            *column = 0;
        } else if ((c >= '0') && (c <= '9') && (expected == ';') && (*row < 1000)) {
            *row = (*row * 10) + (c - '0');
        } else if ((c >= '0') && (c <= '9') && (expected == 'R') && (*column < 1000)) {
            *column = (*column * 10) + (c - '0');
        } else if (c != expected) {
            expected = KEY_ESCAPE;  // Not the answer
        } else if (c == '[') {
            expected = ';';
        } else if (c == ';') {
            expected = 'R';
        } else {
            return true;
        }
    }
}

/* The cursor's place in the far corner is the size */
static void read_size(void) {
    int rows;
    int columns;
    terminal.rows = DEFAULT_ROWS;
    terminal.columns = DEFAULT_COLUMNS;
    send_text("\x1b[999;999H\x1b[6n");
    flush();
    if (read_position(&rows, &columns) && (rows > 0) && (columns > 0)) {
        terminal.rows = (rows < MAX_ROWS) ? rows : MAX_ROWS;
        terminal.columns = (columns < MAX_COLUMNS) ? columns : MAX_COLUMNS;
    }
}

bool terminal_open(void) {
    terminal.used = 0;
    read_size();
    int count = terminal.rows * terminal.columns;
    terminal.wanted = malloc(2 * count * sizeof(Cell));
    if (terminal.wanted == NULL) {
        return false;
    }
    terminal.shown = &terminal.wanted[count];
    for (int i = 0; i < count; i++) {
        terminal.wanted[i] = BLANK;
        terminal.shown[i] = BLANK;
    }
    for (int row = 0; row < terminal.rows; row++) {
        terminal.changed[row].first = 0;
        terminal.changed[row].end = 0;
    }
    terminal.color = NORMAL_COLOR;
    terminal.is_cursor_shown = false;
    terminal.row = UNKNOWN;
    terminal.column = UNKNOWN;
    terminal.terminal_color = NORMAL_COLOR;
    terminal.is_terminal_cursor_on = false;
    // The other screen, so what is there now comes back afterwards, no cursor, normal color, clear
    send_text("\x1b[?1049h\x1b[?25l\x1b[0m\x1b[2J");
    flush();
    return true;
}

void terminal_close(void) {
    // Cleared too, for terminals without another screen
    send_text("\x1b[0m\x1b[2J\x1b[H\x1b[?25h\x1b[?1049l");
    flush();
    free(terminal.wanted);
    terminal.wanted = NULL;
}

int terminal_rows(void) {
    return terminal.rows;
}

int terminal_columns(void) {
    return terminal.columns;
}

void terminal_set_color(int foreground, int background) {
    terminal.color = ((background & 0x0f) << 4) | (foreground & 0x0f);
}

void terminal_clear(void) {
    int count = terminal.rows * terminal.columns;
    for (int i = 0; i < count; i++) {
        terminal.wanted[i] = BLANK;
    }
    for (int row = 0; row < terminal.rows; row++) {
        terminal.changed[row].first = 0;
        terminal.changed[row].end = (uint8_t)terminal.columns;
    }
}

/*
 * Find the part of count characters from column that fits on the row, and
 * mark it as drawn in. Returns how many they are, and the first column of
 * them in first: after column if that is to the left of the screen.
 */
static int start_drawing(int row, int column, int count, int *first) {
    int end = column + count;
    if (column < 0) {
        column = 0;
    }
    if (end > terminal.columns) {
        end = terminal.columns;
    }
    if ((row < 0) || (row >= terminal.rows) || (column >= end)) {
        return 0;
    }
    Range *changed = &terminal.changed[row];
    if (changed->first == changed->end) {
        changed->first = (uint8_t)column;
        changed->end = (uint8_t)end;
    } else {
        if (column < changed->first) {
            changed->first = (uint8_t)column;
        }
        if (end > changed->end) {
            changed->end = (uint8_t)end;
        }
    }
    *first = column;
    return end - column;
}

/* What to show for a character: a control character would move the cursor */
static uint8_t visible(char character) {
    uint8_t c = (uint8_t)character;
    return ((c < ' ') || (c == KEY_RUBOUT)) ? ' ' : c;
}

void terminal_put(int row, int column, char character) {
    terminal_fill(row, column, 1, character);
}

void terminal_print(int row, int column, const char *text) {
    int first;
    int count = start_drawing(row, column, strlen(text), &first);
    if (count > 0) {
        Cell *cell = &terminal.wanted[(row * terminal.columns) + first];
        Cell color = (Cell)(terminal.color << 8);
        text += first - column;
        for (; count > 0; count--) {
            uint8_t c = (uint8_t)*text++;
            // Most characters are as they are: a call for each would take time
            if ((c < ' ') || (c >= KEY_RUBOUT)) {
                c = visible((char)c);
            }
            *cell++ = color | c;
        }
    }
}

void terminal_fill(int row, int column, int count, char character) {
    int first;
    count = start_drawing(row, column, count, &first);
    if (count > 0) {
        Cell *cell = &terminal.wanted[(row * terminal.columns) + first];
        Cell filled = (Cell)((terminal.color << 8) | visible(character));
        for (; count > 0; count--) {
            *cell++ = filled;
        }
    }
}

void terminal_show_cursor(int row, int column) {
    terminal.is_cursor_shown = true;
    terminal.cursor_row = row;
    terminal.cursor_column = column;
}

void terminal_hide_cursor(void) {
    terminal.is_cursor_shown = false;
}

/* The number in the code for a color: base is 30 for the foreground, 40 for the background */
static int color_number(int color, int base) {
    return (color >= COLOR_BRIGHT) ? (base + 60 + (color - COLOR_BRIGHT)) : (base + color);
}

static void send_color(int color) {
    if (color == terminal.terminal_color) {
        return;
    }
    if (color == NORMAL_COLOR) {
        send_text("\x1b[0m");
    } else {
        send_code(color_number(color & 0x0f, 30), color_number(color >> 4, 40), 'm');
    }
    terminal.terminal_color = color;
}

static void send_cell(Cell cell) {
    send_color(cell >> 8);
    if (terminal.used == OUTPUT_SIZE) {
        flush();
    }
    terminal.output[terminal.used++] = (char)(cell & 0xff);
    terminal.column++;
    if (terminal.column == terminal.columns) {
        terminal.row = UNKNOWN;     // Terminals do not agree on where it is after the last column
    }
}

/*
 * Get to column by sending what is there already, if it is only a few
 * characters in the color that is set: shorter than a code, and faster.
 * Returns false if it is not.
 */
static bool pass_gap(int column) {
    Cell *shown = &terminal.shown[terminal.row * terminal.columns];
    if ((column - terminal.column) > LONGEST_GAP) {
        return false;
    }
    for (int i = terminal.column; i < column; i++) {
        if ((shown[i] >> 8) != terminal.terminal_color) {
            return false;
        }
    }
    while (terminal.column < column) {
        send_cell(shown[terminal.column]);
    }
    return true;
}

static void move_to(int row, int column) {
    if ((terminal.row == row) && (terminal.column == column)) {
        return;
    }
    if ((terminal.row == row) && (terminal.column < column)) {
        if (pass_gap(column)) {
            return;
        }
        send_code(column - terminal.column, ONE_NUMBER, 'C');   // Shorter
    } else {
        send_code(row + 1, column + 1, 'H');
    }
    terminal.row = row;
    terminal.column = column;
}

/* Move the rows of a table as terminal_scroll does */
static void move_rows(Cell *table, int first_row, int last_row, int count) {
    Cell *first = &table[first_row * terminal.columns];
    int all = ((last_row - first_row) + 1) * terminal.columns;
    int moved = ((count > 0) ? count : -count) * terminal.columns;  // Cells that become free
    int kept = all - moved;
    Cell *cleared = first;
    if (count > 0) {
        memmove(first, &first[moved], kept * sizeof(Cell));
        cleared = &first[kept];
    } else {
        memmove(&first[moved], first, kept * sizeof(Cell));
    }
    for (int i = 0; i < moved; i++) {
        cleared[i] = BLANK;
    }
}

/* Each row takes its range along: what was drawn in it is still to be sent */
static void move_ranges(int first_row, int last_row, int count) {
    int step = (count > 0) ? 1 : -1;
    int row = (count > 0) ? first_row : last_row;
    for (int left = (last_row - first_row) + 1; left > 0; left--) {
        int from = row + count;
        // Not with ?: vbcc puts a copy of the Range at an odd address then
        if ((from >= first_row) && (from <= last_row)) {
            terminal.changed[row] = terminal.changed[from];
        } else {
            terminal.changed[row].first = 0;
            terminal.changed[row].end = 0;
        }
        row += step;
    }
}

void terminal_scroll(int first_row, int last_row, int count) {
    if (first_row < 0) {
        first_row = 0;
    }
    if (last_row >= terminal.rows) {
        last_row = terminal.rows - 1;
    }
    int height = (last_row - first_row) + 1;
    if ((height <= 0) || (count == 0)) {
        return;
    }
    if ((count >= height) || (count <= -height)) {
        // Nothing is left of them. Also for a single row: an area has at least two
        int color = terminal.color;
        terminal.color = NORMAL_COLOR;
        for (int row = first_row; row <= last_row; row++) {
            terminal_fill(row, 0, terminal.columns, ' ');
        }
        terminal.color = color;
        return;
    }
    move_rows(terminal.wanted, first_row, last_row, count);
    move_rows(terminal.shown, first_row, last_row, count);
    move_ranges(first_row, last_row, count);
    // Delete rows at the top of the area, or insert them: the rest of it moves, nothing below
    send_color(NORMAL_COLOR);       // The new rows get the color that is set
    send_code(first_row + 1, last_row + 1, 'r');
    terminal.row = 0;               // Setting the area moves the cursor there
    terminal.column = 0;
    move_to(first_row, 0);
    send_code((count > 0) ? count : -count, ONE_NUMBER, (count > 0) ? 'M' : 'L');
    send_text("\x1b[r");            // The whole screen again
    terminal.row = 0;
    terminal.column = 0;
}

static void update_row(int row, int first, int end) {
    Cell *wanted = &terminal.wanted[row * terminal.columns];
    Cell *shown = &terminal.shown[row * terminal.columns];
    int length = terminal.columns;  // Only blank cells after this
    while ((length > 0) && (wanted[length - 1] == BLANK)) {
        length--;
    }
    for (int column = first; column < end; column++) {
        if (wanted[column] == shown[column]) {
            continue;
        }
        move_to(row, column);
        if (column >= length) {
            send_color(NORMAL_COLOR);
            send_text("\x1b[K");    // Clears the rest of the row
            for (; column < terminal.columns; column++) {
                shown[column] = BLANK;
            }
            return;
        }
        send_cell(wanted[column]);
        shown[column] = wanted[column];
    }
}

void terminal_update(void) {
    for (int row = 0; row < terminal.rows; row++) {
        Range *changed = &terminal.changed[row];
        if (changed->first != changed->end) {
            update_row(row, changed->first, changed->end);
            changed->first = 0;
            changed->end = 0;
        }
    }
    if (terminal.is_cursor_shown) {
        move_to(terminal.cursor_row, terminal.cursor_column);
    }
    if (terminal.is_cursor_shown != terminal.is_terminal_cursor_on) {
        send_text(terminal.is_cursor_shown ? "\x1b[?25h" : "\x1b[?25l");
        terminal.is_terminal_cursor_on = terminal.is_cursor_shown;
    }
    flush();
}

void terminal_redraw(void) {
    int count = terminal.rows * terminal.columns;
    send_text("\x1b[r\x1b[0m\x1b[2J");
    for (int i = 0; i < count; i++) {
        terminal.shown[i] = BLANK;
    }
    for (int row = 0; row < terminal.rows; row++) {
        terminal.changed[row].first = 0;
        terminal.changed[row].end = (uint8_t)terminal.columns;
    }
    terminal.terminal_color = NORMAL_COLOR;
    terminal.row = UNKNOWN;
    terminal.column = UNKNOWN;
    terminal.is_terminal_cursor_on = !terminal.is_cursor_shown;     // Sent again too
    terminal_update();
}
