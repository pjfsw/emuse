#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "fcntl.h"
#include "string.h"
#include "stdio.h"
#include "unistd.h"
#include "time.h"
#include "text_style.h"
#include "directory_entry.h"

#define SIZE_WIDTH      9
#define DATE_WIDTH      16          // "2026-12-13 21:00"

/* Put the date column into text (DATE_WIDTH + 1 bytes): "2026-12-13 21:00", or "" if the date is unknown */
static void format_date(char *text, time_t modified) {
    text[0] = '\0';
    if (modified != 0) {
        struct tm date;
        gmtime_r(&modified, &date);
        snprintf(text, DATE_WIDTH + 1, "%04d-%02d-%02d %02d:%02d", date.tm_year + 1900, date.tm_mon + 1,
                 date.tm_mday, date.tm_hour, date.tm_min);
    }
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
    char size[SIZE_WIDTH + 2];      // The largest sizes are one digit wider than the column
    char date[DATE_WIDTH + 1];
    while ((result = sysreaddirectory(fd, &entry)) > 0) {
        if (entry.is_hidden && !show_hidden) {
            continue;
        }
        snprintf(size, sizeof(size), "%lu", entry.size);
        format_date(date, entry.modified);
        // One line in one write: w for writable and h for hidden (as protect), size (or Dir), date, name
        printf("%*s  %c%c %*s  %s%s" TEXT_NORMAL "\n",
            SIZE_WIDTH,
            entry.is_directory ? "Dir" : size,
            entry.is_read_only ? '-' : 'w',
            entry.is_hidden ? 'h' : '-',
            DATE_WIDTH,
            date,
            entry.is_directory ? TEXT_BOLD TEXT_BLUE : "",
            entry.name);
    }
    if (result < 0) {
        print_error((*path != '\0') ? path : ".", result);
    }
    sysclose(fd);
}

void command_ls(int argc, char *argv[]) {
    bool show_hidden = false;
    int option;
    while ((option = getopt(argc, argv, "a")) != -1) {
        switch (option) {
            case 'a': show_hidden = true; break;
            default: return;        // getopt has printed what is wrong
        }
    }
    int first = optind;             // The first directory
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
