#include "vga_device.h"
#include "driver.h"
#include "char_device.h"
#include "errors.h"
#include "arch.h"
#include "types.h"

#define FONT_CHARACTERS 128     // As in vga_card.asm
#define FOREGROUND      7       // Light gray, unless a code says something else
#define BACKGROUND      0       // Black
#define BRIGHT          8       // Added to the colors 0-7
#define COLOR(foreground, background) ((uint8_t)(((background) << 4) | (foreground)))
#define NORMAL_COLOR    COLOR(FOREGROUND, BACKGROUND)
#define BLINK_FRAMES    30      // The cursor is on for half a second, then off as long
#define TAB_WIDTH       8
#define PAGE_ROWS_MASK  0xff    // The picture wraps around in a page of 256 pixel rows
#define MAX_PARAMETERS  4       // Of a code: more are skipped
#define PARAMETER_LIMIT 1000    // Larger numbers are not needed, and could overflow

// vga_card.asm
void vga_card_init(void);
void vga_card_clear(void);
void vga_card_flip(void);
void vga_card_scroll(REG("d0") int y);
void vga_card_enable_interrupt(void);
void vga_card_disable_interrupt(void);
int vga_card_acknowledge_interrupt(void);
void vga_card_draw(REG("a0") const uint8_t *text, REG("d0") int count, REG("d1") int x, REG("d2") int y,
                   REG("d3") int color, REG("a1") const uint8_t *font, REG("d4") int height,
                   REG("d5") int cell_bytes);
void vga_card_fill(REG("d0") int bytes, REG("d1") int x, REG("d2") int y, REG("d3") int color,
                   REG("d4") int height);
extern const uint16_t vga_card_width;
extern const uint16_t vga_card_height;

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
    int area_first;             // The rows that scroll: all of them, unless a code says something else
    int area_last;
    int column;                 // columns: the line is full, the next character starts a new one
    int foreground;             // 0-15
    int background;
    bool is_bold;               // Shown as the bright variant of the color
    bool is_inverse;
    uint8_t color;              // Of the next character: the four above together
    bool is_cursor_visible;     // It can be hidden with a code
    State state;
    int parameters[MAX_PARAMETERS]; // The numbers in a code: 0 if left out
    int parameter_count;        // The one being read is the last
    bool is_private;            // The code has a ? after the [
    uint8_t *font;              // As vga_card_draw uses it, see make_font
    Line lines[];               // Then the characters, their colors and the font
} Screen;

static const KernelFunctions *kernel;
static Screen *shown;           // NULL until there is a font

// The cursor blinks from the interrupt, which can come at any time. It must
// not touch the VGA card or the screen while is_drawing is set, by a task
static volatile bool is_drawing;
static bool is_cursor_on;
static int blink_frames;        // Since it was turned on or off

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

/* Turn the ring one line, and scroll the picture as much */
static void turn_ring(Screen *screen, bool is_up) {
    if (is_up) {
        screen->top = (screen->top == (screen->rows - 1)) ? 0 : (screen->top + 1);
        screen->scroll = (screen->scroll + screen->font_height) & PAGE_ROWS_MASK;
    } else {
        screen->top = (screen->top == 0) ? (screen->rows - 1) : (screen->top - 1);
        screen->scroll = (screen->scroll - screen->font_height) & PAGE_ROWS_MASK;
    }
    screen->has_scrolled = true;
}

/*
 * Put the lines where they should be when the rows from first up to and
 * including last scroll one row. With is_ring_turned the ring has done it
 * for most of them, and the rows outside go back to where they were.
 *
 * Moving a row is only to move its Line, but then it must be drawn in the
 * new place. Each goes to the next place, from one end to the other.
 */
static void move_lines(Screen *screen, int first, int last, bool is_up, bool is_ring_turned) {
    int low = is_ring_turned ? 0 : first;
    int high = is_ring_turned ? (screen->rows - 1) : last;
    int step = (is_up == is_ring_turned) ? 1 : -1;
    int row = (step > 0) ? low : high;
    Line carried = *line_at(screen, (step > 0) ? high : low);
    for (int left = (high - low) + 1; left > 0; left--) {
        bool is_in_place = is_ring_turned &&
            (is_up ? ((row >= first) && (row < last)) : ((row > first) && (row <= last)));
        if (!is_in_place) {
            Line *line = line_at(screen, row);
            Line next = *line;
            *line = carried;
            mark_changed(line, 0, screen->columns);
            carried = next;
        }
        row += step;
    }
}

/*
 * Scroll the rows from first up to and including last one row, and clear
 * the one that becomes free. If they are most of the screen all of it
 * scrolls, as then fewer rows must be drawn: those that should not.
 */
static void scroll_rows(Screen *screen, int first, int last, bool is_up) {
    int count = (last - first) + 1;
    bool is_ring_turned = (count * 2) > screen->rows;
    if (is_ring_turned) {
        turn_ring(screen, is_up);
    }
    if (count < screen->rows) {
        move_lines(screen, first, last, is_up, is_ring_turned);
    }
    clear_line(screen, line_at(screen, is_up ? last : first));
    screen->line = line_at(screen, screen->row);
}

static void new_line(Screen *screen) {
    screen->column = 0;
    if (screen->row == screen->area_last) {
        scroll_rows(screen, screen->area_first, screen->area_last, true);
    } else if (screen->row < (screen->rows - 1)) {
        screen->row++;
        screen->line = next_line(screen, screen->line);
    }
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
        *character++ = (c <= VGA_FONT_LAST) ? c : '?';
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

/* Put number (0-999) in decimal at text, returns the position after it */
static char *put_number(char *text, int number) {
    if (number >= 100) {
        *text++ = (char)('0' + (number / 100));
    }
    if (number >= 10) {
        *text++ = (char)('0' + ((number / 10) % 10));
    }
    *text++ = (char)('0' + (number % 10));
    return text;
}

/*
 * Answer where the cursor is, as a terminal does: ESC [ row ; column R,
 * from 1. Programs move it to the far corner first, to know the size.
 */
static void report_cursor(Screen *screen) {
    char answer[12];
    char *text = answer;
    *text++ = 27;
    *text++ = '[';
    text = put_number(text, screen->row + 1);
    *text++ = ';';
    text = put_number(text, cursor_column(screen) + 1);
    *text++ = 'R';
    kernel->add_input(&driver_header, answer, text - answer);
}

static int limit(int value, int lowest, int highest) {
    if (value < lowest) {
        return lowest;
    }
    return (value > highest) ? highest : value;
}

static void move_cursor(Screen *screen, int row, int column) {
    screen->row = limit(row, 0, screen->rows - 1);
    screen->line = line_at(screen, screen->row);
    screen->column = limit(column, 0, screen->columns - 1);
}

/* The rows that scroll, from 1. 0: the first or the last of the screen */
static void set_area(Screen *screen, int first, int last) {
    if (first == 0) {
        first = 1;
    }
    if ((last == 0) || (last > screen->rows)) {
        last = screen->rows;
    }
    if (first < last) {
        screen->area_first = first - 1;
        screen->area_last = last - 1;
        move_cursor(screen, 0, 0);
    }
}

/* Delete rows at the cursor, or insert empty ones: the rest of the area below it moves */
static void move_rows(Screen *screen, int count, bool is_up) {
    if ((screen->row < screen->area_first) || (screen->row > screen->area_last)) {
        return;
    }
    count = limit(count, 1, (screen->area_last - screen->row) + 1);
    for (int i = 0; i < count; i++) {
        scroll_rows(screen, screen->row, screen->area_last, is_up);
    }
    screen->column = 0;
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
 *   ESC [ f ; l r   only rows f to l scroll, from 1. None given: all. The
 *                   cursor goes to the top left corner
 *   ESC [ n M       delete n rows at the cursor, those below it move up
 *   ESC [ n L       insert n rows at the cursor, those below it move down
 *   ESC [ n ; ... m bold, inverse and colors, see set_style
 *   ESC [ 6 n       report where the cursor is
 *   ESC [ ? 25 l    hide the cursor, h: show it
 */
static void run_code(Screen *screen, uint8_t c) {
    int number = screen->parameters[0];
    int last_column = screen->columns - 1;
    int column = cursor_column(screen);
    if (screen->is_private) {
        if ((number == 25) && ((c == 'h') || (c == 'l'))) {
            screen->is_cursor_visible = (c == 'h');
        }
        return;
    }
    switch (c) {
    case 'D':
        screen->column = limit(column - ((number > 0) ? number : 1), 0, last_column);
        break;
    case 'C':
        screen->column = limit(column + ((number > 0) ? number : 1), 0, last_column);
        break;
    case 'H':
        move_cursor(screen, number - 1, screen->parameters[1] - 1);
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
    case 'r':
        set_area(screen, number, screen->parameters[1]);
        break;
    case 'M':
    case 'L':
        move_rows(screen, number, c == 'M');
        break;
    case 'n':
        if (number == 6) {
            report_cursor(screen);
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
        screen->is_private = false;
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
    } else if (c == '?') {
        screen->is_private = true;
    } else {
        screen->state = STATE_SKIP;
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
        vga_card_draw(&line->characters[first], count, first * screen->cell_bytes, y, color, screen->font,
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
            vga_card_fill((end - first) * screen->cell_bytes, first * screen->cell_bytes, y, NORMAL_COLOR, height);
        }
        y += height;            // The VGA card code only uses the low 8 bits
        line = next_line(screen, line);
    }
}

/*
 * Draw the character at the cursor on the page that is not displayed, in
 * inverse if the cursor is on. An empty place is filled: that is most
 * common, and faster.
 */
static void draw_cursor(Screen *screen, bool is_on) {
    int column = cursor_column(screen);
    int x = column * screen->cell_bytes;
    int y = screen->scroll + (screen->row * screen->font_height);
    uint8_t *character = &screen->line->characters[column];
    int color = screen->line->colors[column];
    if (is_on) {
        color = COLOR(color >> 4, color & 0x0f);        // The other way around
    }
    if (*character == ' ') {
        vga_card_fill(screen->cell_bytes, x, y, color, screen->font_height);
    } else {
        vga_card_draw(character, 1, x, y, color, screen->font, screen->font_height, screen->cell_bytes);
    }
}

/* The interrupt handler, 60 times a second */
static int blink_cursor(void) {
    if (!vga_card_acknowledge_interrupt()) {
        return 0;
    }
    blink_frames++;
    if ((blink_frames >= BLINK_FRAMES) && !is_drawing && shown->is_cursor_visible) {
        blink_frames = 0;
        is_cursor_on = !is_cursor_on;
        draw_cursor(shown, is_cursor_on);
        vga_card_flip();
        draw_cursor(shown, is_cursor_on);
    }
    return 1;
}

/*
 * Write the text to the device before, but not the question where the
 * cursor is: this screen answers it, and a program expects one answer.
 */
static void pass_on(CharDevice *device, const char *buffer, int length) {
    static const char question[] = { 27, '[', '6', 'n' };
    const char *end = buffer + length;
    const char *start = buffer;     // Not yet passed on
    const char *p = buffer;
    while (p < end) {
        if ((*p == question[0]) && ((end - p) >= sizeof(question)) &&
            (p[1] == question[1]) && (p[2] == question[2]) && (p[3] == question[3])) {
            device->ops->write(device, start, p - start);
            p += sizeof(question);
            start = p;
        } else {
            p++;
        }
    }
    device->ops->write(device, start, end - start);
}

/*
 * Only one task at a time is here: the console has a lock for it. That is
 * what keeps a second task away from the VGA card. All of the text is put in
 * the lines first and drawn after, so many lines only scroll once.
 */
static void screen_write(REG("a0") CharDevice *device, REG("a1") const char *buffer, REG("d0") int length) {
    Screen *screen = (Screen *)device;
    pass_on(device->overridden, buffer, length);    // First: the serial port sends while this draws
    is_drawing = true;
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
    draw_changes(screen);
    if (screen->is_cursor_visible) {
        draw_cursor(screen, true);
    }
    if (screen->has_scrolled) {
        vga_card_scroll(screen->scroll);
        screen->has_scrolled = false;
    }
    vga_card_flip();
    draw_changes(screen);       // The same on the other page
    if (screen->is_cursor_visible) {
        draw_cursor(screen, true);
    }
    for (int i = 0; i < screen->rows; i++) {
        screen->lines[i].first = 0;
        screen->lines[i].end = 0;
    }
    is_cursor_on = screen->is_cursor_visible;   // Stays on while something is written
    blink_frames = 0;
    is_drawing = false;
}

// The keys come from the device before

static void screen_throttle(REG("a0") CharDevice *device) {
    device->overridden->ops->throttle(device->overridden);
}

static void screen_unthrottle(REG("a0") CharDevice *device) {
    device->overridden->ops->unthrottle(device->overridden);
}

static const CharDeviceOps screen_ops = {
    .write = screen_write,
    .throttle = screen_throttle,
    .unthrottle = screen_unthrottle
};

/* The size of the table from make_font */
static int font_table_size(const VgaFont *font) {
    return FONT_CHARACTERS * font->height * ((font->width > 4) ? 2 : 1);
}

/*
 * The pixels of all characters for one pixel row at a time, as
 * vga_card_draw uses them: the left 4 of each character, then the 2
 * after them if the font is 6 wide.
 */
static void make_font(uint8_t *table, const VgaFont *font) {
    int size = font_table_size(font);
    int row_size = size / font->height;
    for (int i = 0; i < size; i++) {
        table[i] = 0;
    }
    const uint8_t *source = font->rows;
    for (int c = VGA_FONT_FIRST; c <= VGA_FONT_LAST; c++) {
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
static Screen *create_screen(const VgaFont *font) {
    int columns = vga_card_width / font->width;
    int rows = vga_card_height / font->height;
    int lines_size = rows * sizeof(Line);
    int characters_size = columns * rows;
    Screen *screen = kernel->allocate(&driver_header, sizeof(Screen) + lines_size + (2 * characters_size) +
                                      font_table_size(font));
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
    screen->area_first = 0;
    screen->area_last = rows - 1;
    screen->column = 0;
    screen->state = STATE_TEXT;
    reset_colors(screen);
    screen->is_cursor_visible = true;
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

/* The VGA_SET_FONT message */
static int set_font(const VgaFont *font) {
    if ((font == NULL) || ((font->width != 4) && (font->width != 6)) ||
        (font->height == 0) || (font->height > vga_card_height)) {
        return -EINVAL;
    }
    Screen *screen = create_screen(font);
    if (screen == NULL) {
        return -ENOMEM;
    }
    if (shown != NULL) {
        int result = kernel->restore_console(&driver_header);
        if (result < 0) {
            kernel->free(&driver_header, screen);
            return result;
        }
        vga_card_disable_interrupt();
        kernel->free(&driver_header, shown);
    }
    shown = screen;
    vga_card_init();
    is_cursor_on = false;
    blink_frames = 0;
    kernel->set_interrupt(&driver_header, blink_cursor);
    vga_card_enable_interrupt();
    return kernel->override_console(&driver_header, &screen->device);
}

// What driver_header.asm makes the DriverHeader of

const char driver_name[] = VGA_DEVICE;

int driver_start(const KernelFunctions *kernel_functions) {
    kernel = kernel_functions;
    return 0;                   // Later: -ENXIO if there is no VGA card
}

/* The console is restored, so nobody draws. The kernel frees the memory */
void driver_stop(void) {
    if (shown != NULL) {
        vga_card_disable_interrupt();
        vga_card_clear();
    }
}

int driver_control(int command, void *data) {
    switch (command) {
    case VGA_SET_FONT:
        return set_font(data);
    default:
        return -EINVAL;
    }
}
