#include <string.h>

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
