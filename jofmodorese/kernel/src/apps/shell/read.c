#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "stdio.h"

#define SECTOR_SIZE     512
#define BYTES_PER_LINE  16

static const char hex_digits[] = "0123456789ABCDEF";

/*
 * Parse a decimal number that makes up all of text. Returns false if
 * text is empty or has anything but digits.
 */
static bool parse_number(const char *text, uint32_t *value) {
    uint32_t result = 0;
    if (*text == '\0') {
        return false;
    }
    for (; *text != '\0'; text++) {
        if ((*text < '0') || (*text > '9')) {
            return false;
        }
        result = (result * 10) + (*text - '0');
    }
    *value = result;
    return true;
}

/* Write value as digits hex digits at text, returns the position after them */
static char *put_hex_digits(char *text, uint32_t value, int digits) {
    for (int i = digits - 1; i >= 0; i--) {
        text[i] = hex_digits[value & 0xf];
        value >>= 4;
    }
    return text + digits;
}

/*
 * Print one line of the dump: offset, the bytes in hex, then as text.
 * Built in a buffer and written at once: one system call per line.
 */
static void dump_line(const uint8_t *bytes, uint32_t offset) {
    char line[80];
    char *text = put_hex_digits(line, offset, 4);
    *text++ = ':';
    for (int i = 0; i < BYTES_PER_LINE; i++) {
        *text++ = ' ';
        text = put_hex_digits(text, bytes[i], 2);
    }
    *text++ = ' ';
    *text++ = ' ';
    for (int i = 0; i < BYTES_PER_LINE; i++) {
        *text++ = ((bytes[i] >= ' ') && (bytes[i] < 127)) ? bytes[i] : '.';
    }
    *text++ = '\n';
    syswrite(STDOUT, line, text - line);
}

void command_read(int argc, char *argv[]) {
    uint32_t sector;
    if ((argc != 2) || !parse_number(argv[1], &sector)) {
        puts("Usage: read <sector>");
        return;
    }
    uint8_t *buffer = sysmalloc(SECTOR_SIZE);   // Not on the stack: a quarter of it
    if (buffer == NULL) {
        puts("No memory");
        return;
    }
    if (sysreadsector(0, sector, buffer) != 0) {
        puts("Read failed");
    } else {
        for (uint32_t offset = 0; offset < SECTOR_SIZE; offset += BYTES_PER_LINE) {
            dump_line(&buffer[offset], offset);
        }
    }
    sysfree(buffer);
}
