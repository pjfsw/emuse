#include <string.h>
#include <errno.h>

size_t strlen(const char *s) {
    const char *p = s;
    while (*p != '\0') {
        p++;
    }
    return p - s;
}

int strcmp(const char *s1, const char *s2) {
    while ((*s1 != '\0') && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return (unsigned char)*s1 - (unsigned char)*s2;
}

int strncmp(const char *s1, const char *s2, size_t count) {
    while ((count > 0) && (*s1 != '\0') && (*s1 == *s2)) {
        s1++;
        s2++;
        count--;
    }
    return (count == 0) ? 0 : ((unsigned char)*s1 - (unsigned char)*s2);
}

char *strchr(const char *s, int c) {
    while (*s != (char)c) {
        if (*s == '\0') {
            return NULL;
        }
        s++;
    }
    return (char *)s;           // Also for '\0' itself: the end
}

char *strncpy(char *destination, const char *source, size_t count) {
    size_t i = 0;
    for (; (i < count) && (source[i] != '\0'); i++) {
        destination[i] = source[i];
    }
    for (; i < count; i++) {
        destination[i] = '\0';
    }
    return destination;
}

char *strcat(char *destination, const char *source) {
    char *end = destination + strlen(destination);
    while (*source != '\0') {
        *end++ = *source++;
    }
    *end = '\0';
    return destination;
}

void *memchr(const void *address, int value, size_t count) {
    const unsigned char *p = address;
    for (size_t i = 0; i < count; i++) {
        if (p[i] == (unsigned char)value) {
            return (void *)&p[i];
        }
    }
    return NULL;
}

int memcmp(const void *address1, const void *address2, size_t count) {
    const unsigned char *p1 = address1;
    const unsigned char *p2 = address2;
    for (size_t i = 0; i < count; i++) {
        if (p1[i] != p2[i]) {
            return p1[i] - p2[i];
        }
    }
    return 0;
}

// The texts for strerror, as in POSIX
static const struct {
    int error;
    const char *text;
} error_texts[] = {
    { EPERM, "Operation not permitted" },
    { ENOENT, "No such file or directory" },
    { ESRCH, "No such task" },
    { EINTR, "Interrupted" },
    { EIO, "Input/output error" },
    { ENXIO, "No such device" },
    { E2BIG, "Argument list too long" },
    { ENOEXEC, "Not a program" },
    { EBADF, "Bad file descriptor" },
    { ECHILD, "No child task" },
    { EAGAIN, "Resource temporarily unavailable" },
    { ENOMEM, "Out of memory" },
    { EACCES, "Permission denied" },
    { EBUSY, "Device or resource busy" },
    { EEXIST, "File exists" },
    { EXDEV, "Invalid cross-device link" },
    { ENOTDIR, "Not a directory" },
    { EISDIR, "Is a directory" },
    { EINVAL, "Invalid argument" },
    { EMFILE, "Too many open files" },
    { ENOSPC, "No space left" },
    { ESPIPE, "Illegal seek" },
    { EROFS, "Read-only file system" },
    { ERANGE, "Result out of range" },
    { ENAMETOOLONG, "File name too long" },
    { ENOSYS, "Function not implemented" },
    { ENOTEMPTY, "Directory not empty" },
};

char *strerror(int error) {
    for (unsigned int i = 0; i < (sizeof(error_texts) / sizeof(error_texts[0])); i++) {
        if (error_texts[i].error == error) {
            return (char *)error_texts[i].text;
        }
    }
    return "Unknown error";
}
