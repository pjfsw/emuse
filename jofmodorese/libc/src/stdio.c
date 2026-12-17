#include <stdio.h>
#include <string.h>
#include <syscall.h>
#include <errno.h>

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

void perror(const char *s) {
    if ((s != NULL) && (*s != '\0')) {
        syswrite(STDERR, s, strlen(s));
        syswrite(STDERR, ": ", 2);
    }
    const char *text = strerror(errno);
    syswrite(STDERR, text, strlen(text));
    syswrite(STDERR, "\n", 1);
}
