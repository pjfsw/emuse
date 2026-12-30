#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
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

// In this file, not in string.c: the kernel uses string.c too, and has no malloc
char *strdup(const char *s) {
    size_t size = strlen(s) + 1;
    char *copy = malloc(size);
    if (copy != NULL) {
        memcpy(copy, s, size);
    }
    return copy;
}

void exit(int status) {
    sysexit(status);
}

int atoi(const char *s) {
    while ((*s == ' ') || ((*s >= '\t') && (*s <= '\r'))) {
        s++;                    // The white space of C: tab, newline, ... are 9 to 13
    }
    bool is_negative = (*s == '-');
    if ((*s == '-') || (*s == '+')) {
        s++;
    }
    int number = 0;
    while ((*s >= '0') && (*s <= '9')) {
        number = (number * 10) + (*s++ - '0');
    }
    return is_negative ? -number : number;
}
