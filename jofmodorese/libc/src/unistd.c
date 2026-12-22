#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

int errno;

/*
 * A system call's result the POSIX way: the kernel returns a negative
 * error code, a libc call returns -1 and puts the code in errno.
 */
static int result(int value) {
    if (value < 0) {
        errno = -value;
        return -1;
    }
    return value;
}

ssize_t read(int fd, void *buffer, size_t count) {
    return result(sysread(fd, buffer, count));
}

ssize_t write(int fd, const void *buffer, size_t count) {
    return result(syswrite(fd, buffer, count));
}

int open(const char *path, int flags, ...) {
    return result(sysopen(path, flags));
}

int close(int fd) {
    return result(sysclose(fd));
}

off_t lseek(int fd, off_t offset, int whence) {
    if ((whence != SEEK_SET) || (offset < 0)) {
        errno = EINVAL;         // The kernel only sets absolute positions so far
        return -1;
    }
    return result(sysseek(fd, offset));
}
