#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>
#include <syscall.h>
#include <seek.h>             // SEEK_SET, SEEK_CUR and SEEK_END

/* The POSIX names of the standard file descriptors */
#define STDIN_FILENO    STDIN
#define STDOUT_FILENO   STDOUT
#define STDERR_FILENO   STDERR

typedef int ssize_t;            /* A byte count, or -1 for an error */
typedef long off_t;             // A position in a file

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

/*
 * Get the next option from the arguments of main. options has the
 * letters allowed, with a ':' after those that take an argument: "ao:"
 * is for "-a -o file", "-ao file" or "-aofile". Call it until it returns
 * -1: then argv[optind] is the first argument that is not an option.
 *
 *     int option;
 *     while ((option = getopt(argc, argv, "ao:")) != -1) {
 *         switch (option) {
 *             case 'a': show_all = true; break;
 *             case 'o': name = optarg; break;
 *             default: return 1;
 *         }
 *     }
 *
 * Returns the letter, or '?' for an unknown option or a missing
 * argument, after printing which. With a ':' first in options nothing
 * is printed, and a missing argument returns ':'. Options come first:
 * after another argument, or "--", nothing is an option.
 */
int getopt(int argc, char *const argv[], const char *options);

extern char *optarg;            // The argument of the option
extern int optind;              // The next word in argv. Set it to 1 to go through another argv
extern int opterr;              // Set it to 0 to print nothing
extern int optopt;              // The letter, also when getopt returns '?' or ':'

#endif
