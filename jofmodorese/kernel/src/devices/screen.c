#include "screen.h"
#include "errors.h"
#include "syscall.h"
#include "../console.h"
#include "../char_device.h"
#include "../allocator.h"
#include "../scheduler.h"

#define FONT_CHARACTERS 128     // As in screen_card.asm
#define FONT_FIRST      ' '     // The characters in a font
#define FONT_LAST       '~'
#define FOREGROUND      7       // Light gray, unless a code says something else
#define BACKGROUND      0       // Black
#define BRIGHT          8       // Added to the colors 0-7
#define COLOR(foreground, background) ((uint8_t)(((background) << 4) | (foreground)))
#define NORMAL_COLOR    COLOR(FOREGROUND, BACKGROUND)
#define TAB_WIDTH       8
#define PAGE_ROWS_MASK  0xff    // The picture wraps around in a page of 256 pixel rows
#define MAX_PARAMETERS  4       // Of a code: more are skipped
#define PARAMETER_LIMIT 1000    // Larger numbers are not needed, and could overflow

typedef struct {
    uint16_t width;             // In pixels: 4 or 6, what screen_card_draw can draw
    uint16_t height;
    uint8_t rows[];             // For each character, height bytes: bit 7 is the left pixel
} Font;

// screen_card.asm
void screen_card_init(void);
void screen_card_clear(void);
void screen_card_flip(void);
void screen_card_scroll(REG("d0") int y);
void screen_card_draw(REG("a0") const uint8_t *text, REG("d0") int count, REG("d1") int x, REG("d2") int y,
                      REG("d3") int color, REG("a1") const uint8_t *font, REG("d4") int height,
                      REG("d5") int cell_bytes);
void screen_card_fill(REG("d0") int bytes, REG("d1") int x, REG("d2") int y, REG("d3") int color,
                      REG("d4") int height);
extern const uint16_t screen_card_width;
extern const uint16_t screen_card_height;
extern const Font font4x10;
extern const Font font6x8;
extern const Font font6x10;

// By the SCREEN_FONT numbers in syscall.h
static const Font *const fonts[] = {
    [SCREEN_FONT_4X10] = &font4x10,
    [SCREEN_FONT_6X8] = &font6x8,
    [SCREEN_FONT_6X10] = &font6x10
};

// Codes that start with ESC [ move the cursor, clear or set colors, see
// run_code. The others are skipped, so they are not seen as text
typedef enum {
    STATE_TEXT,
    STATE_ESCAPE,               // After ESC
    STATE_CODE,                 // After ESC [, until a letter ends it
    STATE_SKIP                  // As STATE_CODE, for a code that is not known
} State;

// A line of the screen. The characters from first up to, but not
// including, end have changed since they were drawn: none if first == end
typedef struct {
    uint8_t *characters;
    uint8_t *colors;            // Of each character, as COLOR
    uint8_t first;
    uint8_t end;
    uint8_t length;             // Only spaces from here on, that have not been written: filled, not drawn
} Line;

// The lines are a ring: scrolling moves top, not the characters
typedef struct {
    CharDevice device;          // MUST be first: the CharDevice * is cast back to Screen *
    int columns;
    int rows;
    int font_height;
    int cell_bytes;             // In a pixel row of a character: 2 pixels each
    int top;                    // The line at the top of the screen
    int scroll;                 // The pixel row of the page at the top of the screen
    bool has_scrolled;          // Since it was drawn
    int row;                    // Where the next character goes
    Line *line;                 // The one at row
    int column;                 // columns: the line is full, the next character starts a new one
    int foreground;             // 0-15
    int background;
    bool is_bold;               // Shown as the bright variant of the color
    bool is_inverse;
    uint8_t color;              // Of the next character: the four above together
    State state;
    int parameters[MAX_PARAMETERS]; // The numbers in a code: 0 if left out
    int parameter_count;        // The one being read is the last
    uint8_t *font;              // As screen_card_draw uses it, see make_font
    Line lines[];               // Then the characters, their colors and the font
} Screen;

/* The line below line, or the first one of the ring after the last */
static Line *next_line(Screen *screen, Line *line) {
    line++;
    return (line == &screen->lines[screen->rows]) ? screen->lines : line;
}

/* The line at row of the screen */
static Line *line_at(Screen *screen, int row) {
    int index = screen->top + row;
    if (index >= screen->rows) {
        index -= screen->rows;
    }
    return &screen->lines[index];
}

/* The characters from first up to, but not including, end must be drawn */
static void mark_changed(Line *line, int first, int end) {
    if (line->first == line->end) {
        line->first = (uint8_t)first;
        line->end = (uint8_t)end;
        return;
    }
    if (first < line->first) {
        line->first = (uint8_t)first;
    }
    if (end > line->end) {
        line->end = (uint8_t)end;
    }
}

/* Clear the line from column to its end, always to the normal background */
static void clear_from(Screen *screen, Line *line, int column) {
    uint8_t *character = &line->characters[column];
    uint8_t *character_color = &line->colors[column];
    uint8_t *end = &line->characters[screen->columns];
    while (character < end) {
        *character++ = ' ';
        *character_color++ = NORMAL_COLOR;
    }
    mark_changed(line, column, screen->columns);
    if (line->length > column) {
        line->length = (uint8_t)column;
    }
}

static void clear_line(Screen *screen, Line *line) {
    clear_from(screen, line, 0);
}

/* The column the cursor is shown in: on the last character when the line is full */
static int cursor_column(Screen *screen) {
    return (screen->column < screen->columns) ? screen->column : (screen->columns - 1);
}

static void new_line(Screen *screen) {
    screen->column = 0;
    screen->line = next_line(screen, screen->line);
    if (screen->row < (screen->rows - 1)) {
        screen->row++;
        return;
    }
    clear_line(screen, screen->line);   // The top line becomes the new last line
    screen->top++;
    if (screen->top == screen->rows) {
        screen->top = 0;
    }
    screen->scroll = (screen->scroll + screen->font_height) & PAGE_ROWS_MASK;
    screen->has_scrolled = true;
}

/*
 * Put the text up to the first control character in the line, or as much
 * of it as there is room for. Returns the position after it.
 */
static const char *put_text(Screen *screen, const char *text, const char *end) {
    if (screen->column == screen->columns) {
        new_line(screen);
    }
    Line *line = screen->line;
    int column = screen->column;
    uint8_t *character = &line->characters[column];
    uint8_t *character_color = &line->colors[column];
    uint8_t color = screen->color;
    if ((end - text) > (screen->columns - column)) {
        end = text + (screen->columns - column);
    }
    const char *start = text;
    while (text < end) {
        uint8_t c = (uint8_t)*text;
        if (c < ' ') {
            break;
        }
        *character++ = (c <= FONT_LAST) ? c : '?';
        *character_color++ = color;
        text++;
    }
    int after = column + (text - start);
    mark_changed(line, column, after);
    if (after > line->length) {
        line->length = (uint8_t)after;
    }
    screen->column = after;
    return text;
}

static void put_control(Screen *screen, uint8_t c) {
    switch (c) {
    case '\n':
        new_line(screen);
        break;
    case '\r':
        screen->column = 0;
        break;
    case '\b':
        screen->column = cursor_column(screen);
        if (screen->column > 0) {
            screen->column--;
        }
        break;
    case '\t':
        screen->column = (screen->column + TAB_WIDTH) & ~(TAB_WIDTH - 1);
        if (screen->column >= screen->columns) {
            screen->column = screen->columns - 1;
        }
        break;
    case 27:
        screen->state = STATE_ESCAPE;
        break;
    }
}

static int limit(int value, int lowest, int highest) {
    if (value < lowest) {
        return lowest;
    }
    return (value > highest) ? highest : value;
}

static void reset_colors(Screen *screen) {
    screen->foreground = FOREGROUND;
    screen->background = BACKGROUND;
    screen->is_bold = false;
    screen->is_inverse = false;
    screen->color = NORMAL_COLOR;
}

/*
 * One number of an ESC [ ... m code: 0 normal, 1 bold, 7 inverse, 22 and
 * 27 not, 30-37 and 90-97 foreground, 40-47 and 100-107 background, 39 and
 * 49 the normal ones.
 */
static void set_style(Screen *screen, int number) {
    if (number == 0) {
        reset_colors(screen);
    } else if ((number == 1) || (number == 22)) {
        screen->is_bold = (number == 1);
    } else if ((number == 7) || (number == 27)) {
        screen->is_inverse = (number == 7);
    } else if ((number >= 30) && (number <= 37)) {
        screen->foreground = number - 30;
    } else if (number == 39) {
        screen->foreground = FOREGROUND;
    } else if ((number >= 40) && (number <= 47)) {
        screen->background = number - 40;
    } else if (number == 49) {
        screen->background = BACKGROUND;
    } else if ((number >= 90) && (number <= 97)) {
        screen->foreground = (number - 90) + BRIGHT;
    } else if ((number >= 100) && (number <= 107)) {
        screen->background = (number - 100) + BRIGHT;
    }
    int foreground = screen->foreground | (screen->is_bold ? BRIGHT : 0);
    if (screen->is_inverse) {
        screen->color = COLOR(screen->background, foreground);
    } else {
        screen->color = COLOR(foreground, screen->background);
    }
}

/*
 * Do what a code says, after its last character c:
 *
 *   ESC [ n D       cursor n columns left (1 if left out)
 *   ESC [ n C       cursor n columns right
 *   ESC [ r ; c H   cursor to row r and column c, from 1
 *   ESC [ K         clear from the cursor to the end of the line, 2 K: all of it
 *   ESC [ 2 J       clear the screen. The cursor stays
 *   ESC [ n ; ... m bold, inverse and colors, see set_style
 */
static void run_code(Screen *screen, uint8_t c) {
    int number = screen->parameters[0];
    int last_column = screen->columns - 1;
    int column = cursor_column(screen);
    switch (c) {
    case 'D':
        screen->column = limit(column - ((number > 0) ? number : 1), 0, last_column);
        break;
    case 'C':
        screen->column = limit(column + ((number > 0) ? number : 1), 0, last_column);
        break;
    case 'H':
        screen->row = limit(number - 1, 0, screen->rows - 1);
        screen->line = line_at(screen, screen->row);
        screen->column = limit(screen->parameters[1] - 1, 0, last_column);
        break;
    case 'K':
        if ((number == 0) || (number == 2)) {
            clear_from(screen, screen->line, (number == 2) ? 0 : column);
            screen->column = column;
        }
        break;
    case 'J':
        if (number == 2) {
            for (int i = 0; i < screen->rows; i++) {
                clear_line(screen, &screen->lines[i]);
            }
            screen->column = column;
        }
        break;
    case 'm':
        for (int i = 0; (i < screen->parameter_count) && (i < MAX_PARAMETERS); i++) {
            set_style(screen, screen->parameters[i]);
        }
        break;
    }
}

/* A character of a code after ESC */
static void read_code(Screen *screen, uint8_t c) {
    if (screen->state == STATE_ESCAPE) {
        screen->state = (c == '[') ? STATE_CODE : STATE_TEXT;
        screen->parameter_count = 1;
        for (int i = 0; i < MAX_PARAMETERS; i++) {
            screen->parameters[i] = 0;
        }
        return;
    }
    if ((c >= '@') && (c <= '~')) {
        if (screen->state == STATE_CODE) {
            run_code(screen, c);
        }
        screen->state = STATE_TEXT;
    } else if (c == ';') {
        screen->parameter_count++;
    } else if ((c >= '0') && (c <= '9')) {
        if (screen->parameter_count <= MAX_PARAMETERS) {
            int *parameter = &screen->parameters[screen->parameter_count - 1];
            if (*parameter < PARAMETER_LIMIT) {
                *parameter = (*parameter * 10) + (c - '0');
            }
        }
    } else {
        screen->state = STATE_SKIP;     // ESC [ ? 25 h and so on
    }
}

/* Draw the characters of the line from first up to end, all with the same color at a time */
static void draw_text(Screen *screen, Line *line, int first, int end, int y) {
    const uint8_t *next = &line->colors[first];
    const uint8_t *colors_end = &line->colors[end];
    while (next < colors_end) {
        const uint8_t *start = next;
        uint8_t color = *start;
        do {
            next++;
        } while ((next < colors_end) && (*next == color));
        int count = next - start;
        screen_card_draw(&line->characters[first], count, first * screen->cell_bytes, y, color, screen->font,
                         screen->font_height, screen->cell_bytes);
        first += count;
    }
}

/* Draw what has changed on the page that is not displayed */
static void draw_changes(Screen *screen) {
    Line *line = &screen->lines[screen->top];
    int y = screen->scroll;
    int height = screen->font_height;
    for (int row = 0; row < screen->rows; row++) {
        int first = line->first;
        int end = line->end;
        int text_end = (end < line->length) ? end : line->length;
        if (first < text_end) {
            draw_text(screen, line, first, text_end, y);
            first = text_end;
        }
        if (first < end) {
            screen_card_fill((end - first) * screen->cell_bytes, first * screen->cell_bytes, y, NORMAL_COLOR, height);
        }
        y += height;            // The card code only uses the low 8 bits
        line = next_line(screen, line);
    }
}

/*
 * Draw the cursor over what is in its place, on the page that is not
 * displayed. An empty place is filled: that is most common, and faster.
 */
static void draw_cursor(Screen *screen, int y) {
    int column = cursor_column(screen);
    int x = column * screen->cell_bytes;
    uint8_t *character = &screen->line->characters[column];
    int color = screen->line->colors[column];
    color = COLOR(color >> 4, color & 0x0f);        // The other way around
    if (*character == ' ') {
        screen_card_fill(screen->cell_bytes, x, y, color, screen->font_height);
    } else {
        screen_card_draw(character, 1, x, y, color, screen->font, screen->font_height, screen->cell_bytes);
    }
}

/*
 * Only from console_write, which has the console's write_lock: that is
 * what keeps a second task away from the card. All of the text is put in
 * the lines first and drawn after, so many lines only scroll once.
 */
static void screen_write(REG("a0") CharDevice *device, REG("a1") const char *buffer, REG("d0") int length) {
    Screen *screen = (Screen *)device;
    const char *end = buffer + length;
    int column = cursor_column(screen);
    mark_changed(screen->line, column, column + 1);     // Draw over the cursor
    while (buffer < end) {
        uint8_t c = (uint8_t)*buffer;
        if (screen->state != STATE_TEXT) {
            read_code(screen, c);
            buffer++;
        } else if (c < ' ') {
            put_control(screen, c);
            buffer++;
        } else {
            buffer = put_text(screen, buffer, end);
        }
    }
    int cursor_y = screen->scroll + (screen->row * screen->font_height);
    draw_changes(screen);
    draw_cursor(screen, cursor_y);
    if (screen->has_scrolled) {
        screen_card_scroll(screen->scroll);
        screen->has_scrolled = false;
    }
    screen_card_flip();
    draw_changes(screen);       // The same on the other page
    draw_cursor(screen, cursor_y);
    for (int i = 0; i < screen->rows; i++) {
        screen->lines[i].first = 0;
        screen->lines[i].end = 0;
    }
}

// No throttle or unthrottle: the keys come from the serial port
static const CharDeviceOps screen_ops = {
    .write = screen_write
};

/* The size of the table from make_font */
static int font_table_size(const Font *font) {
    return FONT_CHARACTERS * font->height * ((font->width > 4) ? 2 : 1);
}

/*
 * The pixels of all characters for one pixel row at a time, as
 * screen_card_draw uses them: the left 4 of each character, then the 2
 * after them if the font is 6 wide.
 */
static void make_font(uint8_t *table, const Font *font) {
    int size = font_table_size(font);
    int row_size = size / font->height;
    for (int i = 0; i < size; i++) {
        table[i] = 0;
    }
    const uint8_t *source = font->rows;
    for (int c = FONT_FIRST; c <= FONT_LAST; c++) {
        uint8_t *pixels = &table[c];
        for (int row = 0; row < font->height; row++) {
            pixels[0] = *source >> 4;
            if (font->width > 4) {
                pixels[FONT_CHARACTERS] = (*source >> 2) & 3;
            }
            source++;
            pixels += row_size;
        }
    }
}

/* An empty screen, not shown yet. Returns NULL if there is no memory */
static Screen *create_screen(const Font *font) {
    int columns = screen_card_width / font->width;
    int rows = screen_card_height / font->height;
    int lines_size = rows * sizeof(Line);
    int characters_size = columns * rows;
    Screen *screen = allocate_kernel(sizeof(Screen) + lines_size + (2 * characters_size) + font_table_size(font));
    if (screen == NULL) {
        return NULL;
    }
    screen->device.ops = &screen_ops;
    screen->columns = columns;
    screen->rows = rows;
    screen->font_height = font->height;
    screen->cell_bytes = font->width / 2;
    screen->top = 0;
    screen->scroll = 0;
    screen->has_scrolled = false;
    screen->row = 0;
    screen->line = screen->lines;
    screen->column = 0;
    screen->state = STATE_TEXT;
    reset_colors(screen);
    uint8_t *characters = (uint8_t *)&screen->lines[rows];
    for (int i = 0; i < rows; i++) {
        screen->lines[i].characters = characters;
        screen->lines[i].colors = characters + characters_size;
        screen->lines[i].first = 0;
        screen->lines[i].end = 0;
        screen->lines[i].length = 0;
        clear_line(screen, &screen->lines[i]);
        characters += columns;
    }
    screen->font = characters + characters_size;
    make_font(screen->font, font);
    return screen;
}

int k_set_screen(REG("d1") int font_number) {
    Console *console = current->console;
    Screen *screen = NULL;
    if ((font_number < 0) || (font_number >= (int)(sizeof(fonts) / sizeof(fonts[0])))) {
        return -EINVAL;
    }
    if (font_number != SCREEN_OFF) {
        screen = create_screen(fonts[font_number]);
        if (screen == NULL) {
            return -ENOMEM;
        }
    }
    mutex_lock(&console->write_lock);       // Nobody writes to the old one now
    CharDevice *old = console->screen;
    if (screen != NULL) {
        screen_card_init();
    } else if (old != NULL) {
        screen_card_clear();
    }
    console->screen = (CharDevice *)screen;
    mutex_unlock(&console->write_lock);
    if (old != NULL) {
        free_kernel(old);
    }
    return 0;
}
