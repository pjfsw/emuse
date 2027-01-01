#include "terminal.h"
#include "keys.h"

#include "types.h"
#include "stdio.h"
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

// A character in the low byte, and its color in the high one: background in the high nibble
typedef uint16_t Cell;

#define NORMAL_COLOR    ((COLOR_BLACK << 4) | COLOR_WHITE)
#define BLANK           ((Cell)((NORMAL_COLOR << 8) | ' '))
#define UNKNOWN         (-1)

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

void terminal_put(int row, int column, char character) {
    if ((row < 0) || (row >= terminal.rows) || (column < 0) || (column >= terminal.columns)) {
        return;
    }
    uint8_t c = (uint8_t)character;
    if ((c < ' ') || (c == KEY_RUBOUT)) {
        c = ' ';                    // A control character would move the cursor
    }
    terminal.wanted[(row * terminal.columns) + column] = (Cell)((terminal.color << 8) | c);
    Range *changed = &terminal.changed[row];
    if (changed->first == changed->end) {
        changed->first = (uint8_t)column;
        changed->end = (uint8_t)(column + 1);
    } else if (column < changed->first) {
        changed->first = (uint8_t)column;
    } else if (column >= changed->end) {
        changed->end = (uint8_t)(column + 1);
    }
}

void terminal_print(int row, int column, const char *text) {
    while (*text != '\0') {
        terminal_put(row, column, *text++);
        column++;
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

static void move_to(int row, int column) {
    char code[LONGEST_CODE];
    if ((terminal.row == row) && (terminal.column == column)) {
        return;
    }
    if ((terminal.row == row) && (terminal.column < column)) {
        snprintf(code, sizeof(code), "\x1b[%dC", column - terminal.column);     // Shorter
    } else {
        snprintf(code, sizeof(code), "\x1b[%d;%dH", row + 1, column + 1);
    }
    send_text(code);
    terminal.row = row;
    terminal.column = column;
}

/* The number in the code for a color: base is 30 for the foreground, 40 for the background */
static int color_number(int color, int base) {
    return (color >= COLOR_BRIGHT) ? (base + 60 + (color - COLOR_BRIGHT)) : (base + color);
}

static void send_color(int color) {
    char code[LONGEST_CODE];
    if (color == terminal.terminal_color) {
        return;
    }
    if (color == NORMAL_COLOR) {
        send_text("\x1b[0m");
    } else {
        snprintf(code, sizeof(code), "\x1b[%d;%dm", color_number(color & 0x0f, 30), color_number(color >> 4, 40));
        send_text(code);
    }
    terminal.terminal_color = color;
}

static void send_cell(Cell cell) {
    char character = (char)(cell & 0xff);
    send_color(cell >> 8);
    send(&character, 1);
    terminal.column++;
    if (terminal.column == terminal.columns) {
        terminal.row = UNKNOWN;     // Terminals do not agree on where it is after the last column
    }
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
