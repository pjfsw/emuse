#include "output.h"

#include "syscall.h"
#include "string.h"
#include "stdio.h"

/* Print s, without the newline that puts adds */
void print(const char *s) {
    syswrite(STDOUT, s, strlen(s));
}

/* Print s, padded with spaces to at least width characters */
void put_padded(const char *s, int width) {
    print(s);
    for (int n = strlen(s); n < width; n++) {
        putchar(' ');
    }
}

/* Print n in decimal, right aligned in width characters */
void put_uint(unsigned int n, int width) {
    char digits[11];            /* 4294967295 and terminator */
    int i = sizeof(digits) - 1;
    digits[i] = '\0';
    do {
        digits[--i] = '0' + n % 10;
        n /= 10;
    } while (n != 0);
    for (int len = sizeof(digits) - 1 - i; len < width; len++) {
        putchar(' ');
    }
    print(&digits[i]);
}
