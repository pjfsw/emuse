#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>
#include <syscall.h>

/* The POSIX names of the standard file descriptors */
#define STDIN_FILENO    STDIN
#define STDOUT_FILENO   STDOUT
#define STDERR_FILENO   STDERR

typedef int ssize_t;            /* A byte count, or -1 for an error */
typedef long off_t;             // A position in a file

// Where lseek counts from
#define SEEK_SET    0           // The start of the file
#define SEEK_CUR    1           // The position now
#define SEEK_END    2           // The end of the file

// All of these return -1 on error, with the reason in errno (errno.h)

/*
 * Write count bytes from buffer to the file descriptor fd. On the
 * console '\n' is sent as "\r\n", and the bytes of one write are never
 * mixed with other tasks' output. Returns the number written.
 */
ssize_t write(int fd, const void *buffer, size_t count);

/*
 * Read up to count bytes from the file descriptor fd into buffer.
 * Returns the number read, 0 at the end of a file. On the console it
 * waits until at least one byte is there, then returns what is
 * available, and Enter is read as '\n'.
 */
ssize_t read(int fd, void *buffer, size_t count);

/* Close the file descriptor fd, finishing writes. Returns 0 */
int close(int fd);

/*
 * Set the position of fd to offset, counted from whence: SEEK_SET,
 * SEEK_CUR or SEEK_END. Returns the new position, from the start, so
 * lseek(fd, 0, SEEK_END) is the size of the file.
 */
off_t lseek(int fd, off_t offset, int whence);

#endif
