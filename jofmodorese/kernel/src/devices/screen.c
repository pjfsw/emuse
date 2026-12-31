#include "screen.h"
#include "errors.h"
#include "../console.h"
#include "../char_device.h"
#include "../allocator.h"
#include "../scheduler.h"

#define FONT_CHARACTERS 128     // As in screen_card.asm
#define FONT_FIRST      ' '     // The characters in a font
#define FONT_LAST       '~'
#define NORMAL_COLOR    0x07    // Light gray on black
#define TAB_WIDTH       8
#define PAGE_ROWS_MASK  0xff    // The picture wraps around in a page of 256 pixel rows

typedef struct {
    uint16_t width;             // In pixels. screen_card_draw only draws 4
    uint16_t height;
    uint8_t rows[];             // For each character, height bytes: bit 7 is the left pixel
} Font;

// screen_card.asm
void screen_card_init(void);
void screen_card_clear(void);
void screen_card_flip(void);
void screen_card_scroll(REG("d0") int y);
void screen_card_draw(REG("a0") const uint8_t *text, REG("d0") int count, REG("d1") int column, REG("d2") int y,
                      REG("d3") int color, REG("a1") const uint8_t *font, REG("d4") int height);
void screen_card_fill(REG("d0") int count, REG("d1") int column, REG("d2") int y, REG("d3") int color,
                      REG("d4") int height);
extern const uint16_t screen_card_width;
extern const uint16_t screen_card_height;
extern const Font font4x10;

// Codes that start with ESC are skipped, so they are not seen as text
typedef enum {
    STATE_TEXT,
    STATE_ESCAPE,               // After ESC
    STATE_CODE                  // After ESC [, until a letter ends it
} State;

// A line of the screen. The characters from first up to, but not
// including, end have changed since they were drawn: none if first == end
typedef struct {
    uint8_t *characters;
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
    int top;                    // The line at the top of the screen
    int scroll;                 // The pixel row of the page at the top of the screen
    bool has_scrolled;          // Since it was drawn
    int row;                    // Where the next character goes
    Line *line;                 // The one at row
    int column;                 // columns: the line is full, the next character starts a new one
    State state;
    uint8_t *font;              // For each pixel row, the 4 pixels of FONT_CHARACTERS characters
    Line lines[];               // Then the characters and the font
} Screen;

/* The line below line, or the first one of the ring after the last */
static Line *next_line(Screen *screen, Line *line) {
    line++;
    return (line == &screen->lines[screen->rows]) ? screen->lines : line;
}

static void clear_line(Screen *screen, Line *line) {
    for (int i = 0; i < screen->columns; i++) {
        line->characters[i] = ' ';
    }
    line->first = 0;
    line->end = (uint8_t)screen->columns;
    line->length = 0;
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
        text++;
    }
    int after = column + (text - start);
    if (line->first == line->end) {
        line->first = (uint8_t)column;
        line->end = (uint8_t)after;
    } else {
        if (column < line->first) {
            line->first = (uint8_t)column;
        }
        if (after > line->end) {
            line->end = (uint8_t)after;
        }
    }
    if (after > line->length) {
        line->length = (uint8_t)after;
    }
    screen->column = after;
    return text;
}

static void put_control(Screen *screen, uint8_t c) {
    int last_column = screen->columns - 1;
    switch (c) {
    case '\n':
        new_line(screen);
        break;
    case '\r':
        screen->column = 0;
        break;
    case '\b':
        if (screen->column > last_column) {
            screen->column = last_column;       // A full line: the cursor is on its last character
        }
        if (screen->column > 0) {
            screen->column--;
        }
        break;
    case '\t':
        screen->column = (screen->column + TAB_WIDTH) & ~(TAB_WIDTH - 1);
        if (screen->column > last_column) {
            screen->column = last_column;
        }
        break;
    case 27:
        screen->state = STATE_ESCAPE;
        break;
    }
}

/* A character of a code after ESC */
static void skip_code(Screen *screen, uint8_t c) {
    if (screen->state == STATE_ESCAPE) {
        screen->state = (c == '[') ? STATE_CODE : STATE_TEXT;
    } else if ((c >= '@') && (c <= '~')) {
        screen->state = STATE_TEXT;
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
            screen_card_draw(&line->characters[first], text_end - first, first, y, NORMAL_COLOR, screen->font, height);
            first = text_end;
        }
        if (first < end) {
            screen_card_fill(end - first, first, y, NORMAL_COLOR, height);
        }
        y += height;            // The card code only uses the low 8 bits
        line = next_line(screen, line);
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
    while (buffer < end) {
        uint8_t c = (uint8_t)*buffer;
        if (screen->state != STATE_TEXT) {
            skip_code(screen, c);
            buffer++;
        } else if (c < ' ') {
            put_control(screen, c);
            buffer++;
        } else {
            buffer = put_text(screen, buffer, end);
        }
    }
    draw_changes(screen);
    if (screen->has_scrolled) {
        screen_card_scroll(screen->scroll);
        screen->has_scrolled = false;
    }
    screen_card_flip();
    draw_changes(screen);       // The same on the other page
    for (int i = 0; i < screen->rows; i++) {
        screen->lines[i].first = 0;
        screen->lines[i].end = 0;
    }
}

// No throttle or unthrottle: the keys come from the serial port
static const CharDeviceOps screen_ops = {
    .write = screen_write
};

/* The pixels of all characters for one pixel row at a time, as screen_card_draw uses them */
static void make_font(uint8_t *table, const Font *font) {
    for (int i = 0; i < (FONT_CHARACTERS * font->height); i++) {
        table[i] = 0;
    }
    const uint8_t *source = font->rows;
    for (int c = FONT_FIRST; c <= FONT_LAST; c++) {
        uint8_t *pixels = &table[c];
        for (int row = 0; row < font->height; row++) {
            *pixels = *source++ >> 4;
            pixels += FONT_CHARACTERS;
        }
    }
}

/* An empty screen, not shown yet. Returns NULL if there is no memory */
static Screen *create_screen(const Font *font) {
    int columns = screen_card_width / font->width;
    int rows = screen_card_height / font->height;
    int lines_size = rows * sizeof(Line);
    int characters_size = columns * rows;
    Screen *screen = allocate_kernel(sizeof(Screen) + lines_size + characters_size + (FONT_CHARACTERS * font->height));
    if (screen == NULL) {
        return NULL;
    }
    screen->device.ops = &screen_ops;
    screen->columns = columns;
    screen->rows = rows;
    screen->font_height = font->height;
    screen->top = 0;
    screen->scroll = 0;
    screen->has_scrolled = false;
    screen->row = 0;
    screen->line = screen->lines;
    screen->column = 0;
    screen->state = STATE_TEXT;
    uint8_t *characters = (uint8_t *)&screen->lines[rows];
    for (int i = 0; i < rows; i++) {
        screen->lines[i].characters = characters;
        clear_line(screen, &screen->lines[i]);
        characters += columns;
    }
    screen->font = characters;
    make_font(screen->font, font);
    return screen;
}

int k_set_screen(REG("d1") int is_on) {
    Console *console = current->console;
    Screen *screen = NULL;
    if (is_on) {
        screen = create_screen(&font4x10);
        if (screen == NULL) {
            return -ENOMEM;
        }
    }
    mutex_lock(&console->write_lock);       // Nobody writes to the old one now
    CharDevice *old = console->screen;
    if (is_on) {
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
