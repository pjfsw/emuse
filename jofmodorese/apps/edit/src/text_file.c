#include "text_file.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define PROGRESS_SIZE   8000    // Bytes, almost half a second of reading: no progress bar for smaller files
#define PROGRESS_STEPS  20      // The width of the bar. It is only drawn when it gets longer: that takes time

static char buffer[512];        // A sector: the card gets whole ones
static char line[MAX_LINE_LENGTH];

// The line is drawn again on top of itself. It fits in the 53 columns of the
// graphics card
static void showProgress(const char *path, int steps) {
    printf("\r%.20s [%-*.*s] %3d%%", path, PROGRESS_STEPS, steps, "####################",
           (steps * 100) / PROGRESS_STEPS);
}

static void clearProgress(void) {
    printf("\r\x1b[K");
}

// size is that of the file, to show the progress, or 0 to not show it
static int readLines(Text *text, int fd, const char *path, int size) {
    char *next = line;          // Where the next character of the line goes
    char *const lineEnd = &line[MAX_LINE_LENGTH - 1];
    int count;
    int done = 0;
    int shownSteps = -1;
    bool fits = true;

    while ((count = read(fd, buffer, sizeof(buffer))) > 0) {
        if (size > 0) {
            done += count;
            int steps = done / (size / PROGRESS_STEPS);
            if (steps != shownSteps) {
                showProgress(path, steps);
                shownSteps = steps;
            }
        }
        // Done for every character in the file, so each test in here costs time
        const char *const bufferEnd = &buffer[count];
        for (const char *from = buffer; from < bufferEnd; from++) {
            unsigned char c = *from;

            if ((c < ' ') || (c >= 0x80)) {     // Only a few are: the rest pass with these two tests
                if (c == '\n') {
                    *next = '\0';
                    fits = appendLine(text, line) && fits;
                    next = line;
                    continue;
                }
                if (c == '\r') {
                    continue;
                }
                if (c == '\t') {
                    c = ' ';
                } else if (c >= 0x80) {
                    c = '?';
                }
            }
            *next++ = c;

            if (next == lineEnd) {
                *next = '\0';
                appendLine(text, line);
                next = line;
                fits = false;   // The rest of it becomes another line
            }
        }
    }
    if (count < 0) {
        return -errno;
    }
    if (next > line) {
        *next = '\0';           // The last line has no newline
        fits = appendLine(text, line) && fits;
    }
    return fits ? 0 : LOAD_DOES_NOT_FIT;
}

int loadText(Text *text, const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return (errno == ENOENT) ? 0 : -errno;
    }
    int size = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    if (size < PROGRESS_SIZE) {
        size = 0;
    }
    int result = readLines(text, fd, path, size);
    if (size > 0) {
        clearProgress();
    }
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
