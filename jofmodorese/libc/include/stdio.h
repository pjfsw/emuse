#ifndef _STDIO_H
#define _STDIO_H

#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <seek.h>             // SEEK_SET, SEEK_CUR and SEEK_END

#define EOF (-1)

/*
 * An open file, as fopen returns it. There is no buffer: each fread and
 * fwrite is a system call, so read and write in large pieces.
 */
typedef struct {
    int  fd;
    bool is_error;                  // Reading or writing has failed
    bool is_end;                    // Reading has reached the end
} FILE;

#define FOPEN_MAX   8               // Files open at a time, with the first three: as many as the kernel allows

extern FILE __files[FOPEN_MAX];

#define stdin       (&__files[0])
#define stdout      (&__files[1])
#define stderr      (&__files[2])

/*
 * Open the file at path. mode is "r" to read, "w" to write a new file
 * or replace an old one, "a" to write at the end; with a '+' after it
 * both read and write. A 'b' is ignored. Returns NULL if it fails, with
 * the reason in errno.
 */
FILE *fopen(const char *path, const char *mode);

/* Close file, finishing writes. Returns 0, or EOF if that failed: then the file may not be complete */
int fclose(FILE *file);

/*
 * Read count elements of size bytes into buffer. Returns how many whole
 * ones were read: fewer at the end of the file (feof) or after an error
 * (ferror).
 */
size_t fread(void *buffer, size_t size, size_t count, FILE *file);

/* Write count elements of size bytes. Returns how many whole ones were written: fewer after an error */
size_t fwrite(const void *buffer, size_t size, size_t count, FILE *file);

/*
 * Read a line into line, with its newline, at most size bytes with the
 * '\0'. A longer line is continued by the next call: it has no newline
 * yet. On the console the line can be edited until Enter, and does not
 * get longer than fits. Returns line, or NULL at the end of the file,
 * after an error, or if Ctrl-C was pressed (feof).
 */
char *fgets(char *line, int size, FILE *file);

/*
 * Set the position in file to offset, counted from whence: SEEK_SET,
 * SEEK_CUR or SEEK_END. Returns 0, or -1 with the reason in errno.
 */
int fseek(FILE *file, long offset, int whence);

/* The position in file, from the start, or -1 */
long ftell(FILE *file);

/* Back to the start of file, and forget its errors */
void rewind(FILE *file);

/* Write what is still in the buffer. There is none, so this does nothing: for programs that expect it */
int fflush(FILE *file);

/* Not 0 if fread has tried to read past the end of file */
int feof(FILE *file);

/* Not 0 if reading or writing file has failed */
int ferror(FILE *file);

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

/* As printf, to file: fprintf(stderr, ...) */
int fprintf(FILE *file, const char *format, ...);

/* As fprintf, with the arguments in list */
int vfprintf(FILE *file, const char *format, va_list list);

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
