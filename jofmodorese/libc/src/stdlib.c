#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <syscall.h>

void *malloc(size_t size) {
    void *address = sysmalloc(size);
    if (address == NULL) {
        errno = ENOMEM;
    }
    return address;
}

void free(void *address) {
    sysfree(address);
}

void *calloc(size_t count, size_t size) {
    if ((size != 0) && (count > ((size_t)-1 / size))) {
        errno = ENOMEM;         // count * size does not fit in 32 bits
        return NULL;
    }
    size *= count;
    void *address = malloc(size);
    if (address != NULL) {
        memset(address, 0, size);
    }
    return address;
}
