#include "keys.h"

#include "syscall.h"
#include "stdio.h"

#define SEQUENCE_TIMEOUT    50      // Milliseconds: the characters of a sequence come right after each other
#define POLL_INTERVAL       5       // Milliseconds between looks at the console, rounded up to a timer tick

int read_character(int timeout) {
    if (timeout >= 0) {
        unsigned int start = sysuptimemilliseconds();
        while (sysinputwaiting(STDIN) <= 0) {
            if ((sysuptimemilliseconds() - start) >= (unsigned int)timeout) {
                return KEY_NONE;
            }
            syssleep(POLL_INTERVAL);
        }
    }
    return getchar();
}

/*
 * Escape sequences are ESC [ or ESC O, an optional number and a final
 * character. ESC with nothing right after it is the Escape key itself.
 */
int read_key(int timeout) {
    int key = read_character(timeout);
    if (key != KEY_ESCAPE) {
        return key;
    }
    key = read_character(SEQUENCE_TIMEOUT);
    if (key == KEY_NONE) {
        return KEY_ESCAPE;
    }
    if ((key != '[') && (key != 'O')) {
        return KEY_UNKNOWN;
    }
    int number = 0;
    while (((key = read_character(SEQUENCE_TIMEOUT)) >= '0') && (key <= '9')) {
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
        if (number == 5) {
            return KEY_PAGE_UP;
        }
        if (number == 6) {
            return KEY_PAGE_DOWN;
        }
        return KEY_UNKNOWN;
    default:
        return KEY_UNKNOWN;     // F-keys...: not used (yet)
    }
}
