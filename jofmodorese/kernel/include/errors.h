#ifndef KERNEL_ERRORS_H
#define KERNEL_ERRORS_H

// Error codes, numbered as in POSIX/Linux. Functions return 0 or more
// on success and a negative code on failure: return -EIO, not EIO.
// Drivers translate their own hardware errors (BIOS, MMC, ATA, ...)
// into these, so nothing above a driver sees hardware details.

#define EPERM    1      // Not allowed: supervisor tasks can not be killed
#define ENOENT   2      // No such file or directory
#define ESRCH    3      // No such task
#define EINTR    4      // Interrupted: the task was killed while waiting
#define EIO      5      // I/O error: the device failed
#define ENXIO    6      // No such device
#define E2BIG    7      // Argument list too long
#define ENOEXEC  8      // Not a program: not a hunk file, or a broken one
#define EBADF    9      // Bad file descriptor
#define ECHILD  10      // No such child task to wait for
#define EAGAIN  11      // Out of resources (task slots, ...), try again later
#define ENOMEM  12      // Out of memory
#define EACCES  13      // Permission denied: the file is read-only
#define EBUSY   16      // In use: the file is open, or it is the root of a volume
#define EEXIST  17      // The name is taken: a file or directory is there already
#define EXDEV   18      // The new name is on another volume: a file can only be copied there
#define ENOTDIR 20      // Not a directory
#define EISDIR  21      // Is a directory
#define EINVAL  22      // Invalid argument
#define EMFILE  24      // Too many open files in the task
#define ENOSPC  28      // No space left on the device
#define ESPIPE  29      // Cannot seek: the console
#define EROFS   30      // The file can not be written (a read-only file system)
#define ERANGE  34      // Result does not fit in the buffer
#define ENAMETOOLONG 36 // A name in the path is too long
#define ENOSYS  38      // No such system call
#define ENOTEMPTY 39    // The directory is not empty

#endif
