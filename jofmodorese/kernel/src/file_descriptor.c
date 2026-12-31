#include "file_descriptor.h"
#include "file_system.h"
#include "console.h"
#include "scheduler.h"
#include "syscall.h"
#include "errors.h"
#include "fcntl.h"
#include "unistd.h"             // SEEK_SET, SEEK_CUR and SEEK_END, from the libc

// Only the task itself uses its files table (and the scheduler, while
// creating it), so it needs no lock

/* The open file fd of the current task, or NULL if fd is not open */
static File *get_file(int fd) {
    if ((fd < 0) || (fd >= MAX_OPEN_FILES)) {
        return NULL;
    }
    return current->files[fd];
}

static int close_file(File *file) {
    if (file->ops->close == NULL) {
        return 0;               // Never freed: the console
    }
    return file->ops->close(file);
}

void file_descriptors_init(Task *task) {
    for (int fd = 0; fd < MAX_OPEN_FILES; fd++) {
        task->files[fd] = NULL;
    }
    // Only the console is passed on: sharing other open files with a
    // child needs a count of users on each File, so it is closed once
    if (task->console != NULL) {
        File *console = console_file(task->console);
        task->files[STDIN] = console;
        task->files[STDOUT] = console;
        task->files[STDERR] = console;
    }
}

void file_descriptors_close_all(Task *task) {
    for (int fd = 0; fd < MAX_OPEN_FILES; fd++) {
        if (task->files[fd] != NULL) {
            close_file(task->files[fd]);
            task->files[fd] = NULL;
        }
    }
}

int k_open(REG("d1") const char *path, REG("d2") int flags) {
    if (path == NULL) {
        return -EINVAL;
    }
    int fd = 0;
    while ((fd < MAX_OPEN_FILES) && (current->files[fd] != NULL)) {
        fd++;
    }
    if (fd == MAX_OPEN_FILES) {
        return -EMFILE;
    }
    File *file;
    int result = file_open(path, &file);
    if ((result == -ENOENT) && ((flags & O_CREAT) != 0)) {
        result = file_create(path, &file);
    }
    if (result < 0) {
        return result;
    }
    if ((flags & O_ACCMODE) != O_RDONLY) {
        if (file->is_directory) {
            result = -EISDIR;
        } else if (file->ops->open_for_writing == NULL) {
            result = -EROFS;
        } else {
            result = file->ops->open_for_writing(file);
        }
        if (result < 0) {
            close_file(file);
            return result;
        }
        if (((flags & O_TRUNC) != 0) && (file->ops->truncate != NULL)) {
            file->ops->truncate(file);
        }
    }
    current->files[fd] = file;
    return fd;
}

int k_close(REG("d1") int fd) {
    File *file = get_file(fd);
    if (file == NULL) {
        return -EBADF;
    }
    current->files[fd] = NULL;
    return close_file(file);
}

/* k_read and k_read_raw, which is the same for files that have no read_raw */
static int read_file(int fd, char *buffer, int length, bool is_raw) {
    File *file = get_file(fd);
    if ((file == NULL) || (file->ops->read == NULL)) {
        return -EBADF;
    }
    if ((buffer == NULL) || (length < 0)) {
        return -EINVAL;
    }
    if (length == 0) {
        return 0;               // Do not wait for nothing
    }
    if (is_raw && (file->ops->read_raw != NULL)) {
        return file->ops->read_raw(file, buffer, length);
    }
    return file->ops->read(file, buffer, length);
}

int k_read(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length) {
    return read_file(fd, buffer, length, false);
}

int k_read_raw(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length) {
    return read_file(fd, buffer, length, true);
}

int k_input_waiting(REG("d1") int fd) {
    File *file = get_file(fd);
    if (file == NULL) {
        return -EBADF;
    }
    if (file->ops->input_waiting == NULL) {
        return -EINVAL;
    }
    return file->ops->input_waiting(file);
}

int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length) {
    File *file = get_file(fd);
    if ((file == NULL) || (file->ops->write == NULL) || !file->writable) {
        return -EBADF;          // Not open, or not opened for writing
    }
    if ((buffer == NULL) || (length < 0)) {
        return -EINVAL;
    }
    return file->ops->write(file, buffer, length);
}

int k_read_directory(REG("d1") int fd, REG("a1") DirectoryEntry *entry) {
    File *file = get_file(fd);
    if (file == NULL) {
        return -EBADF;
    }
    if (file->ops->read_directory == NULL) {
        return -ENOTDIR;
    }
    if (entry == NULL) {
        return -EINVAL;
    }
    return file->ops->read_directory(file, entry);
}

int k_seek(REG("d1") int fd, REG("a1") int whence, REG("d2") int offset) {
    File *file = get_file(fd);
    if (file == NULL) {
        return -EBADF;
    }
    if (file->ops->seek == NULL) {
        return -ESPIPE;
    }
    uint32_t start;             // What offset counts from
    if (whence == SEEK_SET) {
        start = 0;
    } else if (whence == SEEK_CUR) {
        start = file->position;
    } else if (whence == SEEK_END) {
        start = file->size;
    } else {
        return -EINVAL;
    }
    // Before the start of the file is an error, and past 2 GB would look like one: both are negative
    int position = (int)(start + (uint32_t)offset);
    if (position < 0) {
        return -EINVAL;
    }
    return file->ops->seek(file, (uint32_t)position);
}
