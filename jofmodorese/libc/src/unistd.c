#include <unistd.h>

ssize_t write(int fd, const void *buffer, size_t count) {
    return syswrite(fd, buffer, count);
}
