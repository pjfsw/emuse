#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>
#include <syscall.h>

/* The POSIX names of the standard file descriptors */
#define STDIN_FILENO    STDIN
#define STDOUT_FILENO   STDOUT
#define STDERR_FILENO   STDERR

typedef int ssize_t;            /* A byte count, or -1 for an error */

/*
 * Write count bytes from buffer to the file descriptor fd. For now only
 * STDOUT_FILENO and STDERR_FILENO, both the task's console, where '\n'
 * is sent as "\r\n". The bytes of one write are never mixed with other
 * tasks' output. Returns count, or -1 on error.
 */
ssize_t write(int fd, const void *buffer, size_t count);

#endif
