#ifndef _FILE_DESCRIPTOR_H
#define _FILE_DESCRIPTOR_H

#include "arch.h"
#include "types.h"
#include "task.h"
#include "file.h"

// File descriptors: the number a task uses for an open file is its place
// in the task's files table. The system calls on them are below.

/* Fill in the files table of a new task: its console on STDIN, STDOUT and STDERR, the rest free */
void file_descriptors_init(Task *task);

/* Close all open files of task, when it exits. Not with interrupts disabled */
void file_descriptors_close_all(Task *task);

/*
 * The SYS_OPEN system call: open path (see path.h) with flags from
 * fcntl.h: O_RDONLY, O_WRONLY or O_RDWR, and O_TRUNC and O_CREAT.
 * Without O_CREAT the file must exist. Returns the fd, -EMFILE if the
 * table is full, -EISDIR for a directory opened for writing, -EROFS
 * for a file that can not be written, -EACCES for a read-only one,
 * -EBUSY if it is open for writing, or to be opened for writing and
 * open at all, or the error from file_open or file_create (-ENOENT,
 * -ENOTDIR, -EINVAL, -ENOSPC...).
 */
int k_open(REG("d1") const char *path, REG("d2") int flags);

/* The SYS_CLOSE system call: finishes writes. Returns 0, -EBADF, or an error from finishing them (-EIO) */
int k_close(REG("d1") int fd);

/*
 * The SYS_READ system call: read up to length bytes from fd. The
 * console waits until at least one is there. Returns the number read,
 * 0 at the end of a file, or -EBADF, -EISDIR, -EINVAL, -EIO.
 */
int k_read(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length);

/* The SYS_READ_RAW system call: as k_read, but the console's bytes exactly as they came, for binary data */
int k_read_raw(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length);

/*
 * The SYS_INPUT_WAITING system call: the number of characters k_read
 * can return from fd now, without waiting. Returns 0 or more, -EBADF,
 * or -EINVAL if fd is not the console.
 */
int k_input_waiting(REG("d1") int fd);

/* The SYS_WRITE system call: write length bytes to fd. Returns the number written, or -EBADF, -EINVAL */
int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length);

/*
 * The SYS_READ_DIRECTORY system call: read the next entry of the
 * directory open as fd. Returns 1, 0 when there are no more, or
 * -EBADF, -ENOTDIR, -EINVAL, -EIO.
 */
int k_read_directory(REG("d1") int fd, REG("a1") DirectoryEntry *entry);

/*
 * The SYS_SEEK system call: set the position of fd to offset bytes from
 * the start (whence SEEK_SET), the position now (SEEK_CUR) or the end
 * (SEEK_END). Past the end is allowed. Directories: only to 0, to read
 * them again. Returns the position, or -EBADF, -ESPIPE (the console),
 * or -EINVAL, also for a position before the start.
 */
int k_seek(REG("d1") int fd, REG("a1") int whence, REG("d2") int offset);

#endif
