#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>

#define PRINT_BUFFER_SIZE   128     // On the stack: most lines go out in one write
#define MAX_DIGITS          11      // Of a 32-bit number, in octal
#define NO_PRECISION        (-1)

// Where the text goes: to a file through buffer, or only into buffer
typedef struct {
    int    fd;                      // NO_FILE for snprintf
    char  *buffer;
    size_t size;
    size_t used;                    // Characters in buffer
    int    length;                  // All characters so far, also those there was no room for
    bool   failed;                  // A write failed
} Output;

#define NO_FILE (-1)

// What stands between the '%' and the conversion: "%-08.3d"
typedef struct {
    bool left;                      // '-': spaces after instead of before
    bool zeros;                     // '0': zeros instead of spaces before a number
    char plus;                      // '+' or ' ': shown before a positive number, or '\0'
    int  width;                     // At least this many characters
    int  precision;                 // At most this many of a string, at least this many digits of a number
} Format;

/* Write what is in the buffer to the file */
static void flush(Output *output) {
    if ((output->used > 0) && (write(output->fd, output->buffer, output->used) != (ssize_t)output->used)) {
        output->failed = true;
    }
    output->used = 0;
}

static void put_character(Output *output, char c) {
    if ((output->used == output->size) && (output->fd != NO_FILE)) {
        flush(output);
    }
    if (output->used < output->size) {
        output->buffer[output->used++] = c;
    }
    output->length++;
}

/* Put length characters of text: as put_character for each, but a whole piece at a time */
static void put_text(Output *output, const char *text, int length) {
    output->length += length;
    while (length > 0) {
        if ((output->used == output->size) && (output->fd != NO_FILE)) {
            flush(output);
        }
        size_t room = output->size - output->used;
        if (room == 0) {
            return;                 // snprintf's buffer is full
        }
        int count = ((size_t)length < room) ? length : (int)room;
        char *to = output->buffer + output->used;
        output->used += count;
        length -= count;
        do {
            *to++ = *text++;
        } while (--count != 0);
    }
}

static void put_repeated(Output *output, char c, int count) {
    for (int i = 0; i < count; i++) {
        put_character(output, c);
    }
}

/* Put length characters of text, with sign and zeros before it, and spaces around it up to the width */
static void put_field(Output *output, const Format *format, const char *sign, int zeros,
                      const char *text, int length) {
    int sign_length = (*sign != '\0') ? (int)strlen(sign) : 0;
    int spaces = format->width - sign_length - zeros - length;
    if ((spaces > 0) && !format->left) {
        put_repeated(output, ' ', spaces);
    }
    if (sign_length > 0) {
        put_text(output, sign, sign_length);
    }
    if (zeros > 0) {
        put_repeated(output, '0', zeros);
    }
    put_text(output, text, length);
    if ((spaces > 0) && format->left) {
        put_repeated(output, ' ', spaces);
    }
}

/* Put value in base (8, 10 or 16), with digits as the digits, after sign */
static void put_number(Output *output, const Format *format, const char *sign, unsigned int value,
                       unsigned int base, const char *digits) {
    char text[MAX_DIGITS];
    int first = MAX_DIGITS;         // The digits are made from the last one
    while (value > 0xFFFF) {
        unsigned int quotient = value / base;
        text[--first] = digits[value - (quotient * base)];
        value = quotient;
    }
    // The rest fits in 16 bits, which the 68000 divides in one instruction
    unsigned short rest = (unsigned short)value;
    unsigned short divisor = (unsigned short)base;
    while (rest != 0) {
        unsigned short quotient = rest / divisor;
        text[--first] = digits[(unsigned short)(rest - (unsigned short)(quotient * divisor))];
        rest = quotient;
    }
    int length = MAX_DIGITS - first;
    int minimum = (format->precision == NO_PRECISION) ? 1 : format->precision;  // 0 is no digits so far
    if (format->zeros && !format->left && (format->precision == NO_PRECISION)) {
        int room = format->width - (int)strlen(sign);
        minimum = (room > minimum) ? room : minimum;
    }
    int zeros = (minimum > length) ? (minimum - length) : 0;
    put_field(output, format, sign, zeros, &text[first], length);
}

static void put_signed(Output *output, const Format *format, int value) {
    char sign[2] = { format->plus, '\0' };
    unsigned int magnitude = (unsigned int)value;
    if (value < 0) {
        sign[0] = '-';
        magnitude = 0 - magnitude;  // Unsigned, so it also works for the lowest number
    }
    put_number(output, format, sign, magnitude, 10, "0123456789");
}

static void put_string(Output *output, const Format *format, const char *s) {
    if (s == NULL) {
        s = "(null)";
    }
    int length = 0;                 // Not strlen: with a precision, s needs no '\0'
    while (((format->precision == NO_PRECISION) || (length < format->precision)) && (s[length] != '\0')) {
        length++;
    }
    put_field(output, format, "", 0, s, length);
}

/* Read a number from *text, and move *text past it */
static int read_number(const char **text) {
    int number = 0;
    while ((**text >= '0') && (**text <= '9')) {
        number = (number * 10) + (*(*text)++ - '0');
    }
    return number;
}

/* All the printf functions: put format, with the arguments in list, into output */
static void format_output(Output *output, const char *text, va_list list) {
    while (*text != '\0') {
        const char *start = text;
        while ((*text != '%') && (*text != '\0')) {
            text++;
        }
        if (text != start) {
            put_text(output, start, (int)(text - start));   // The plain text up to the next '%'
            continue;
        }
        text++;
        Format format = { false, false, '\0', 0, NO_PRECISION };

        bool is_flag = true;
        while (is_flag) {
            switch (*text) {
                case '-': format.left = true; break;
                case '0': format.zeros = true; break;
                case '+': format.plus = '+'; break;
                case ' ': format.plus = (format.plus == '\0') ? ' ' : format.plus; break;
                default: is_flag = false; break;
            }
            if (is_flag) {
                text++;
            }
        }
        if (*text == '*') {
            text++;
            format.width = va_arg(list, int);
            if (format.width < 0) {
                format.left = true;
                format.width = -format.width;
            }
        } else {
            format.width = read_number(&text);
        }
        if (*text == '.') {
            text++;
            if (*text == '*') {
                text++;
                format.precision = va_arg(list, int);
                if (format.precision < 0) {
                    format.precision = NO_PRECISION;
                }
            } else {
                format.precision = read_number(&text);
            }
        }
        while ((*text == 'l') || (*text == 'h') || (*text == 'z')) {
            text++;                 // int, long and size_t are all 32 bits
        }

        char c;
        switch (*text) {
            case 'd':
            case 'i':
                put_signed(output, &format, va_arg(list, int));
                break;
            case 'u':
                put_number(output, &format, "", va_arg(list, unsigned int), 10, "0123456789");
                break;
            case 'x':
                put_number(output, &format, "", va_arg(list, unsigned int), 16, "0123456789abcdef");
                break;
            case 'X':
                put_number(output, &format, "", va_arg(list, unsigned int), 16, "0123456789ABCDEF");
                break;
            case 'o':
                put_number(output, &format, "", va_arg(list, unsigned int), 8, "01234567");
                break;
            case 'p':
                put_number(output, &format, "0x", (unsigned int)va_arg(list, void *), 16, "0123456789abcdef");
                break;
            case 's':
                put_string(output, &format, va_arg(list, const char *));
                break;
            case 'c':
                c = (char)va_arg(list, int);
                put_field(output, &format, "", 0, &c, 1);
                break;
            case '%':
                put_character(output, '%');
                break;
            default:
                // Not supported: show it as it is, so the mistake can be seen
                while (start < text) {
                    put_character(output, *start++);
                }
                continue;           // With the character after it, if there is one
        }
        text++;
    }
}

/* Print to the file descriptor fd. Returns the number of characters, or -1 */
static int print_to(int fd, const char *format, va_list list) {
    char buffer[PRINT_BUFFER_SIZE];
    Output output = { fd, buffer, PRINT_BUFFER_SIZE, 0, 0, false };
    format_output(&output, format, list);
    flush(&output);
    return output.failed ? -1 : output.length;
}

int vprintf(const char *format, va_list list) {
    return print_to(STDOUT_FILENO, format, list);
}

int vfprintf(FILE *file, const char *format, va_list list) {
    int length = print_to(file->fd, format, list);
    file->is_error |= (length < 0);
    return length;
}

int fprintf(FILE *file, const char *format, ...) {
    va_list list;
    va_start(list, format);
    int length = vfprintf(file, format, list);
    va_end(list);
    return length;
}

int printf(const char *format, ...) {
    va_list list;
    va_start(list, format);
    int length = vprintf(format, list);
    va_end(list);
    return length;
}

int vsnprintf(char *buffer, size_t size, const char *format, va_list list) {
    Output output = { NO_FILE, buffer, (size > 0) ? (size - 1) : 0, 0, 0, false };
    format_output(&output, format, list);
    if (size > 0) {
        buffer[output.used] = '\0';
    }
    return output.length;
}

int snprintf(char *buffer, size_t size, const char *format, ...) {
    va_list list;
    va_start(list, format);
    int length = vsnprintf(buffer, size, format, list);
    va_end(list);
    return length;
}
