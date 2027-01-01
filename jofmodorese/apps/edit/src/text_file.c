#include "text_file.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static char buffer[512];        // A sector: the card gets whole ones
static char line[MAX_LINE_LENGTH];

static int readLines(Text *text, int fd) {
    int length = 0;
    int count;

    while ((count = read(fd, buffer, sizeof(buffer))) > 0) {
        for (int i = 0; i < count; i++) {
            char c = buffer[i];

            if (c == '\n') {
                line[length] = '\0';
                appendLine(text, line);
                length = 0;
                continue;
            }
            if (c == '\r') {
                continue;
            }
            if (c == '\t') {
                c = ' ';
            }
            if ((unsigned char)c >= 0x80) {
                c = '?';
            }
            line[length++] = c;

            if (length == MAX_LINE_LENGTH - 1) {
                line[length] = '\0';
                appendLine(text, line);
                length = 0;
            }
        }
    }
    if (count < 0) {
        return -errno;
    }
    if (length > 0) {
        line[length] = '\0';    // The last line has no newline
        appendLine(text, line);
    }
    return 0;
}

int loadText(Text *text, const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return (errno == ENOENT) ? 0 : -errno;
    }
    int result = readLines(text, fd);
    close(fd);
    return result;
}

// Write count bytes of buffer. Returns 0, or a negative error code
static int writeBuffer(int fd, int count) {
    int written = write(fd, buffer, count);
    if (written < 0) {
        return -errno;
    }
    return (written < count) ? -ENOSPC : 0;     // Not all of it: the file could not grow
}

static int writeLines(Text *text, int fd) {
    int total = 0;
    int used = 0;
    int result;

    for (int i = 0; i < text->count; i++) {
        const char *next = getLine(text, i);
        bool isEnd;
        do {
            isEnd = (*next == '\0');
            buffer[used++] = isEnd ? '\n' : *next++;
            if (used == sizeof(buffer)) {
                result = writeBuffer(fd, used);
                if (result < 0) {
                    return result;
                }
                total += used;
                used = 0;
            }
        } while (!isEnd);
    }
    if (used > 0) {
        result = writeBuffer(fd, used);
        if (result < 0) {
            return result;
        }
    }
    return total + used;
}

int saveText(Text *text, const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) {
        return -errno;
    }
    int result = writeLines(text, fd);
    if ((close(fd) < 0) && (result >= 0)) {
        return -errno;          // Closing finishes the writes
    }
    return result;
}
