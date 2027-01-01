#include "console.h"

int getChar() {
    int key;
    do {
        key = congetc();        
    } while (key == CONEOF);
    return key;
}

#define DEFAULT_WIDTH   80      // If the terminal gives no usable answer
#define DEFAULT_HEIGHT  24
#define MIN_WIDTH       20      // Room for the status line
#define MIN_HEIGHT      3
#define MAX_SKIPPED     64      // Give up after this many characters without an answer

/*
 * Ask the terminal for its size: move the cursor as far as it goes, and
 * ask where it is. The answer is ESC [ row ; column R. Keys pressed
 * while the program was loading come before it, and are skipped.
 */
static void getSize(int *w, int *h) {
    int row = 0;
    int col = 0;
    char expected = 27;         // The next part of the answer: ESC, '[', ';' or 'R'

    *w = DEFAULT_WIDTH;
    *h = DEFAULT_HEIGHT;

    consetcrs(99,99);

    conputs("\x1b[6n");

    for (int i = 0; i < MAX_SKIPPED; i++) {
        int c = getChar();

        if (c == 27) {
            // Also in the middle of something else, such as an arrow key
            expected = '[';
            row = 0;
            col = 0;
        } else if ((expected == ';') && (c >= '0') && (c <= '9')) {
            row = row * 10 + (c - '0');
        } else if ((expected == 'R') && (c >= '0') && (c <= '9')) {
            col = col * 10 + (c - '0');
        } else if (c != expected) {
            expected = 27;      // Not the answer
        } else if (c == '[') {
            expected = ';';
        } else if (c == ';') {
            expected = 'R';
        } else {
            if ((col >= MIN_WIDTH) && (row >= MIN_HEIGHT)) {
                *w = col;
                *h = row;
            }
            return;
        }
    }
}

int conwidth() {
    int w;
    int h;
    getSize(&w, &h);
    return w;
}

int conheight() {
    int w;
    int h;
    getSize(&w, &h);
    return h;
}

static void putNumber(int number) {
    if (number > 9) {
        conputc((number/10)+'0');
    }
    conputc((number%10)+'0');
}

void consetarea(int top, int bottom) {
    conputc(27);
    conputc('[');
    putNumber(top);
    conputc(';');
    putNumber(bottom);
    conputc('r');
}

void conresetarea() {
    conputs("\x1b" "[r");
}

void conscrollup() {
    conputs("\x1b" "D");
}

void conscrolldown() {
    conputs("\x1b" "M");
}

void concrsoff() {
    conputs("\x1b[?25l");
}

void concrson() {
    conputs("\x1b[?25h");
}

void concrssave() {
    conputs("\x1b""7");
}

void concrsrestore() {
    conputs("\x1b""8");
}

