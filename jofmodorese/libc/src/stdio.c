#include <stdio.h>
#include <string.h>
#include <syscall.h>

int getchar(void) {
    unsigned char character;
    if (sysread(STDIN, &character, 1) != 1) {
        return EOF;
    }
    return character;
}

int putchar(int c) {
    unsigned char character = c;
    if (syswrite(STDOUT, &character, 1) != 1) {
        return EOF;
    }
    return character;
}

int puts(const char *s) {
    if (syswrite(STDOUT, s, strlen(s)) < 0 || syswrite(STDOUT, "\n", 1) != 1) {
        return EOF;
    }
    return 0;
}
