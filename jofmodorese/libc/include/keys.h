#ifndef _KEYS_H
#define _KEYS_H

// Keys as they come from the terminal, one character each
#define KEY_NONE        (-1)        // No key in time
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
#define KEY_PAGE_UP     0x107
#define KEY_PAGE_DOWN   0x108
#define KEY_UNKNOWN     0x1FF

#define WAIT_FOREVER    (-1)

/*
 * The next character from the console, or KEY_NONE if there is none within
 * timeout milliseconds. 0 does not wait, WAIT_FOREVER waits until there is
 * one.
 */
int read_character(int timeout);

/*
 * The next key: a character, or a KEY_ code for keys that are sent as
 * several characters. timeout as in read_character.
 */
int read_key(int timeout);

#endif
