#ifndef _SHELL_OUTPUT_H
#define _SHELL_OUTPUT_H

// Output helpers shared by the shell and its commands

/* Print s, without the newline that puts adds */
void print(const char *s);

/* Print s, padded with spaces to at least width characters */
void put_padded(const char *s, int width);

/* Print n in decimal, right aligned in width characters */
void put_uint(unsigned int n, int width);

/* Print "what: message" for a negative error code from a system call */
void print_error(const char *what, int error);

#endif
