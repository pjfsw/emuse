// Snake: eat, grow, and do not hit the wall or yourself.
//
// Arrow keys or w, a, s and d turn, space pauses, q quits. The field is as
// large as the terminal allows. A place in it is two characters wide, as
// characters are about twice as high as they are wide.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "keys.h"
#include "syscall.h"
#include "terminal.h"

#define FIELD_TOP       2           // Row of the first place: the score and the wall are above it
#define FIELD_LEFT      1
#define SMALLEST_FIELD  8           // Places in each direction
#define START_LENGTH    4
#define SLOWEST_STEP    160         // Milliseconds from one step to the next at the start
#define FASTEST_STEP    60
#define STEP_CHANGE     3           // Faster by this for each apple

typedef enum {
    PLACE_EMPTY,
    PLACE_SNAKE,
    PLACE_APPLE
} Place;

typedef struct {
    int width;                      // Of the field, in places
    int height;
    uint8_t *field;                 // A Place for each, row by row
    // The snake's places, as numbers in field: a ring as large as the
    // field, with the head last
    uint16_t *body;
    int tail;                       // Index in body
    int length;
    int row;                        // Of the head
    int column;
    int row_step;                   // Which way it goes
    int column_step;
    int score;
    int best_score;
    uint32_t random;
} Game;

static Game game;

/* A number from 0 up to, but not including, limit */
static int random_number(int limit) {
    game.random ^= game.random << 13;       // Xorshift, by George Marsaglia
    game.random ^= game.random >> 17;
    game.random ^= game.random << 5;
    return (int)((game.random >> 8) % (uint32_t)limit);
}

static void draw_place(int row, int column, const char *text, int color) {
    terminal_set_color(color, COLOR_BLACK);
    terminal_print(FIELD_TOP + row, FIELD_LEFT + (column * 2), text);
}

static void draw_body(int row, int column) {
    draw_place(row, column, "[]", COLOR_GREEN);
}

static void draw_head(void) {
    draw_place(game.row, game.column, "@@", COLOR_GREEN | COLOR_BRIGHT);
}

static void draw_score(void) {
    char text[40];
    snprintf(text, sizeof(text), "Score: %d   Best: %d", game.score, game.best_score);
    terminal_set_color(COLOR_WHITE | COLOR_BRIGHT, COLOR_BLACK);
    terminal_print(0, 0, text);
}

static void draw_wall(void) {
    int right = FIELD_LEFT + (game.width * 2);
    int bottom = FIELD_TOP + game.height;
    terminal_set_color(COLOR_CYAN, COLOR_BLACK);
    for (int column = FIELD_LEFT - 1; column <= right; column++) {
        terminal_put(FIELD_TOP - 1, column, '=');
        terminal_put(bottom, column, '=');
    }
    for (int row = FIELD_TOP; row < bottom; row++) {
        terminal_put(row, FIELD_LEFT - 1, '|');
        terminal_put(row, right, '|');
    }
}

/* Put an apple in an empty place. Returns false if there is none left */
static bool add_apple(void) {
    int count = game.width * game.height;
    if (game.length >= count) {
        return false;
    }
    int place = random_number(count);
    while (game.field[place] != PLACE_EMPTY) {
        place++;
        if (place == count) {
            place = 0;
        }
    }
    game.field[place] = PLACE_APPLE;
    draw_place(place / game.width, place % game.width, "()", COLOR_RED | COLOR_BRIGHT);
    return true;
}

/* The head's place becomes a part of the snake */
static void add_head(void) {
    int size = game.width * game.height;
    int place = (game.row * game.width) + game.column;
    game.body[(game.tail + game.length) % size] = (uint16_t)place;
    game.length++;
    game.field[place] = PLACE_SNAKE;
}

static void remove_tail(void) {
    int place = game.body[game.tail];
    game.tail = (game.tail + 1) % (game.width * game.height);
    game.length--;
    game.field[place] = PLACE_EMPTY;
    draw_place(place / game.width, place % game.width, "  ", COLOR_WHITE);
}

static void start_game(void) {
    int size = game.width * game.height;
    for (int i = 0; i < size; i++) {
        game.field[i] = PLACE_EMPTY;
    }
    game.tail = 0;
    game.length = 0;
    game.score = 0;
    game.row = game.height / 2;
    game.column = 0;
    game.row_step = 0;
    game.column_step = 1;
    terminal_clear();
    draw_wall();
    draw_score();
    add_head();
    while (game.length < START_LENGTH) {
        draw_body(game.row, game.column);
        game.column++;
        add_head();
    }
    draw_head();
    add_apple();
}

/* One step ahead. Returns false if the snake hits something, or fills the field */
static bool step(void) {
    int row = game.row + game.row_step;
    int column = game.column + game.column_step;
    if ((row < 0) || (row >= game.height) || (column < 0) || (column >= game.width)) {
        return false;
    }
    int place = (row * game.width) + column;
    bool has_eaten = (game.field[place] == PLACE_APPLE);
    if (!has_eaten) {
        remove_tail();              // First: the head can go where the tail was
    }
    if (game.field[place] == PLACE_SNAKE) {
        return false;
    }
    draw_body(game.row, game.column);
    game.row = row;
    game.column = column;
    add_head();
    draw_head();
    if (has_eaten) {
        game.score++;
        if (game.score > game.best_score) {
            game.best_score = game.score;
        }
        draw_score();
        return add_apple();
    }
    return true;
}

/* Turn, but not straight back */
static void turn(int row_step, int column_step, int last_row_step, int last_column_step) {
    if ((row_step == -last_row_step) && (column_step == -last_column_step)) {
        return;
    }
    game.row_step = row_step;
    game.column_step = column_step;
}

/* Show text in the middle, and wait for a key */
static int ask(const char *text, int length) {
    terminal_set_color(COLOR_BLACK, COLOR_WHITE);
    terminal_print(terminal_rows() / 2, (terminal_columns() - length) / 2, text);
    terminal_update();
    return read_key(WAIT_FOREVER);
}

static bool is_quit(int key) {
    return (key == 'q') || (key == KEY_CONTROL_C);
}

/* Until the game is over. Returns false to quit */
static bool play(void) {
    start_game();
    unsigned int start = sysuptimemilliseconds();   // Of this step
    while (true) {
        terminal_update();
        int delay = SLOWEST_STEP - (game.score * STEP_CHANGE);
        if (delay < FASTEST_STEP) {
            delay = FASTEST_STEP;
        }
        // Keys until it is time for the next step: the last one counts
        int row_step = game.row_step;
        int column_step = game.column_step;
        int left = delay - (int)(sysuptimemilliseconds() - start);
        while (left > 0) {
            int key = read_key(left);
            switch (key) {
            case KEY_UP:
            case 'w':
                turn(-1, 0, row_step, column_step);
                break;
            case KEY_DOWN:
            case 's':
                turn(1, 0, row_step, column_step);
                break;
            case KEY_LEFT:
            case 'a':
                turn(0, -1, row_step, column_step);
                break;
            case KEY_RIGHT:
            case 'd':
                turn(0, 1, row_step, column_step);
                break;
            case ' ':
                read_key(WAIT_FOREVER);         // Paused until any key
                start = sysuptimemilliseconds();
                break;
            default:
                if (is_quit(key)) {
                    return false;
                }
                break;
            }
            left = delay - (int)(sysuptimemilliseconds() - start);
        }
        start += delay;             // Not the time now: the pace stays even if this one was late
        if (!step()) {
            return true;
        }
    }
}

int main(void) {
    if (!terminal_open()) {
        printf("snake: not enough memory\n");
        return 1;
    }
    game.width = (terminal_columns() - 2) / 2;
    game.height = terminal_rows() - 3;
    if ((game.width < SMALLEST_FIELD) || (game.height < SMALLEST_FIELD)) {
        terminal_close();
        printf("snake: the terminal is too small\n");
        return 1;
    }
    int size = game.width * game.height;
    game.field = malloc(size);
    game.body = malloc(size * sizeof(uint16_t));
    if ((game.field == NULL) || (game.body == NULL)) {
        terminal_close();
        printf("snake: not enough memory\n");
        return 1;
    }
    game.random = sysuptimemilliseconds() | 1;  // Not 0: that would stay 0
    while (play()) {
        static const char text[] = " Game over. Enter: again, q: quit ";
        int key;
        do {
            key = ask(text, sizeof(text) - 1);
        } while ((key != KEY_ENTER) && !is_quit(key));
        if (is_quit(key)) {
            break;
        }
    }
    terminal_close();
    printf("Best score: %d\n", game.best_score);
    return 0;
}
