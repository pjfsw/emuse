#include <unistd.h>

ssize_t read(int fd, void *buffer, size_t count) {
    return sysread(fd, buffer, count);
}

ssize_t write(int fd, const void *buffer, size_t count) {
    return syswrite(fd, buffer, count);
}
