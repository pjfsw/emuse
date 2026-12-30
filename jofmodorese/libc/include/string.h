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

/*
 * Copy at most count characters of source to destination. If source is
 * shorter, the rest is filled with '\0'; if not, destination is not
 * terminated. Returns destination.
 */
char *strncpy(char *destination, const char *source, size_t count);

/* Append source to the end of destination, which must have room. Returns destination */
char *strcat(char *destination, const char *source);

/* A short text for an error code from errno.h (ENOENT: "No such file or directory") */
char *strerror(int error);

/* Fill count bytes at address with value (its low byte). Returns address. In assembly: arch/m68k/memory.asm */
void *memset(void *address, int value, size_t count);

/* Copy count bytes from source to destination, which must not overlap. Returns destination. Also in memory.asm */
void *memcpy(void *destination, const void *source, size_t count);

/* As memcpy, but they may overlap */
void *memmove(void *destination, const void *source, size_t count);

#endif
