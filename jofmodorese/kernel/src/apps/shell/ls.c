#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "fcntl.h"
#include "string.h"
#include "time.h"
#include "directory_entry.h"

#define SIZE_WIDTH      9
#define DATE_WIDTH      16          // "2026-12-13 21:00"

/* Write n right aligned in width characters at text, returns the position after it */
static char *put_number(char *text, unsigned int n, int width, char padding) {
    char digits[11];
    int count = 0;
    do {
        digits[count++] = '0' + (n % 10);
        n /= 10;
    } while (n != 0);
    for (int i = count; i < width; i++) {
        *text++ = padding;
    }
    while (count > 0) {
        *text++ = digits[--count];
    }
    return text;
}

static char *put_text(char *text, const char *s) {
    while (*s != '\0') {
        *text++ = *s++;
    }
    return text;
}

/* The date column: "2026-12-13 21:00", or spaces if the date is unknown */
static char *put_date(char *text, time_t modified) {
    if (modified == 0) {
        for (int i = 0; i < DATE_WIDTH; i++) {
            *text++ = ' ';
        }
        return text;
    }
    struct tm date;
    gmtime_r(&modified, &date);
    text = put_number(text, date.tm_year + 1900, 4, '0');
    *text++ = '-';
    text = put_number(text, date.tm_mon + 1, 2, '0');
    *text++ = '-';
    text = put_number(text, date.tm_mday, 2, '0');
    *text++ = ' ';
    text = put_number(text, date.tm_hour, 2, '0');
    *text++ = ':';
    text = put_number(text, date.tm_min, 2, '0');
    return text;
}

/* List the directory at path ("" is the current one), hidden entries too if show_hidden */
static void list_directory(const char *path, bool show_hidden) {
    int fd = sysopen(path, O_RDONLY);
    if (fd < 0) {
        print_error((*path != '\0') ? path : ".", fd);
        return;
    }
    DirectoryEntry entry;
    int result;
    while ((result = sysreaddirectory(fd, &entry)) > 0) {
        if (entry.is_hidden && !show_hidden) {
            continue;
        }
        // One line, written at once: size (or Dir), date, name
        char line[SIZE_WIDTH + DATE_WIDTH + FILE_NAME_SIZE + 4];
        char *text = line;
        if (entry.is_directory) {
            for (int i = 3; i < SIZE_WIDTH; i++) {
                *text++ = ' ';
            }
            text = put_text(text, "Dir");
        } else {
            text = put_number(text, entry.size, SIZE_WIDTH, ' ');
        }
        *text++ = ' ';
        *text++ = ' ';
        text = put_date(text, entry.modified);
        *text++ = ' ';
        *text++ = ' ';
        text = put_text(text, entry.name);
        *text++ = '\n';
        syswrite(STDOUT, line, text - line);
    }
    if (result < 0) {
        print_error((*path != '\0') ? path : ".", result);
    }
    sysclose(fd);
}

void command_ls(int argc, char *argv[]) {
    // Options first, then the directories
    bool show_hidden = false;
    int first = 1;
    for (; (first < argc) && (argv[first][0] == '-'); first++) {
        if ((argv[first][1] == 'a') && (argv[first][2] == '\0')) {
            show_hidden = true;
        } else {
            print(argv[0]);
            print(": unknown option ");
            print(argv[first]);
            print("\n");
            return;
        }
    }
    if (first == argc) {
        list_directory("", show_hidden);
        return;
    }
    // Several directories: each with its name above it, as ls does
    for (int i = first; i < argc; i++) {
        if ((argc - first) > 1) {
            print((i > first) ? "\n" : "");
            print(argv[i]);
            print(":\n");
        }
        list_directory(argv[i], show_hidden);
    }
}
