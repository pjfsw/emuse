#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

// One for each file descriptor, at its number: so none has to be
// allocated, and the first three are stdin, stdout and stderr
FILE __files[FOPEN_MAX] = {
    { STDIN_FILENO, false, false },
    { STDOUT_FILENO, false, false },
    { STDERR_FILENO, false, false }
};

/* The flags for open from mode, "r", "w+", "rb"..., or -1 if it is not a mode */
static int open_flags(const char *mode) {
    int flags;
    switch (*mode) {
        case 'r': flags = 0; break;
        case 'w': flags = O_CREAT | O_TRUNC; break;
        case 'a': flags = O_CREAT; break;
        default: return -1;
    }
    bool is_update = false;
    for (const char *c = mode + 1; *c != '\0'; c++) {
        if (*c == '+') {
            is_update = true;
        } else if (*c != 'b') {
            return -1;              // 'b' is allowed but means nothing: all files are binary
        }
    }
    if (is_update) {
        return flags | O_RDWR;
    }
    return flags | ((*mode == 'r') ? O_RDONLY : O_WRONLY);
}

FILE *fopen(const char *path, const char *mode) {
    int flags = open_flags(mode);
    if (flags < 0) {
        errno = EINVAL;
        return NULL;
    }
    int fd = open(path, flags);
    if (fd < 0) {
        return NULL;
    }
    if (fd >= FOPEN_MAX) {
        close(fd);
        errno = EMFILE;
        return NULL;
    }
    if (*mode == 'a') {
        lseek(fd, 0, SEEK_END);     // Nobody else can write to it, so the end stays where it is
    }
    FILE *file = &__files[fd];
    file->fd = fd;
    file->is_error = false;
    file->is_end = false;
    return file;
}

int fclose(FILE *file) {
    return (close(file->fd) < 0) ? EOF : 0;
}

size_t fread(void *buffer, size_t size, size_t count, FILE *file) {
    size_t length = size * count;
    if (length == 0) {
        return 0;
    }
    size_t done = 0;
    while (done < length) {
        ssize_t result = read(file->fd, (char *)buffer + done, length - done);
        if (result <= 0) {
            file->is_end |= (result == 0);
            file->is_error |= (result < 0);
            break;
        }
        done += result;             // The console returns what there is: go on until all has come
    }
    return done / size;
}

size_t fwrite(const void *buffer, size_t size, size_t count, FILE *file) {
    size_t length = size * count;
    if (length == 0) {
        return 0;
    }
    size_t done = 0;
    while (done < length) {
        ssize_t result = write(file->fd, (const char *)buffer + done, length - done);
        if (result <= 0) {
            file->is_error = true;  // After a part that still fitted on a full disk, the next one fails
            break;
        }
        done += result;
    }
    return done / size;
}

int feof(FILE *file) {
    return file->is_end;
}

int ferror(FILE *file) {
    return file->is_error;
}

int fseek(FILE *file, long offset, int whence) {
    if (lseek(file->fd, offset, whence) < 0) {
        return -1;
    }
    file->is_end = false;
    return 0;
}

long ftell(FILE *file) {
    return lseek(file->fd, 0, SEEK_CUR);
}

void rewind(FILE *file) {
    fseek(file, 0, SEEK_SET);
    file->is_error = false;
}

int fflush(FILE *file) {
    return 0;                       // Nothing is ever waiting in a buffer
}
