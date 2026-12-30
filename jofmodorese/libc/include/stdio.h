#ifndef _STDIO_H
#define _STDIO_H

#include <stddef.h>
#include <stdarg.h>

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

/*
 * Write format to standard output, with the arguments put in where it
 * has a '%': %d %i %u %x %X %o %c %s %p, and %% for a '%'. With the
 * flags '-', '0', '+' and ' ', a width and a precision, either of them
 * also as '*': "%-10s", "%04x", "%.*s". No %f, no 64-bit numbers, and
 * no '#'. Returns the number of characters, or -1 if writing failed.
 */
int printf(const char *format, ...);

/* As printf, with the arguments in list (stdarg.h) */
int vprintf(const char *format, va_list list);

/*
 * As printf, but into buffer: at most size characters with the '\0',
 * which is always there (unless size is 0). Returns the length of the
 * whole text: if that is size or more, it did not fit.
 */
int snprintf(char *buffer, size_t size, const char *format, ...);

/* As snprintf, with the arguments in list (stdarg.h) */
int vsnprintf(char *buffer, size_t size, const char *format, va_list list);

/*
 * Write s, ": " and the text for errno to standard error, then a
 * newline: why the last libc call failed. Only the text if s is NULL
 * or "".
 */
void perror(const char *s);

#endif
