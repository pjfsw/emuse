#ifndef _STDLIB_H
#define _STDLIB_H

#include <stddef.h>

/*
 * Allocate size bytes. What is in them is not set. Returns NULL if
 * there is no room (errno is ENOMEM), or if size is 0. Each call is a
 * system call: for many small pieces, allocate one large block and
 * divide it. Memory that is not freed is freed when the program ends.
 */
void *malloc(size_t size);

/* Free the block at address, from malloc or calloc. NULL does nothing */
void free(void *address);

/* As malloc, for count elements of size bytes, filled with zeros */
void *calloc(size_t count, size_t size);

#endif
