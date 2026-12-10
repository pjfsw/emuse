#ifndef _STDIO_H
#define _STDIO_H

#define EOF (-1)

/*
 * Wait for a character from standard input. Enter is read as '\n'.
 * Returns it as an unsigned char, or EOF
 */
int getchar(void);

/* Write c to standard output. Returns c as an unsigned char, or EOF */
int putchar(int c);

/*
 * Write s and a newline to standard output. Returns a non-negative
 * number, or EOF. Two writes: another task's output can come between
 * the string and the newline.
 */
int puts(const char *s);

#endif
