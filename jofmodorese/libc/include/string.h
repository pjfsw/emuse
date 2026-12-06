#ifndef _STRING_H
#define _STRING_H

#include <stddef.h>

/* Length of a zero-terminated string, not counting the terminator */
size_t strlen(const char *s);

/*
 * Compare two strings. Returns 0 if equal, < 0 if s1 sorts before s2,
 * > 0 if after (characters compared as unsigned char).
 */
int strcmp(const char *s1, const char *s2);

#endif
