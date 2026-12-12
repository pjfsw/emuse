#ifndef _ALLOCATOR_H
#define _ALLOCATOR_H

#include "arch.h"
#include "types.h"

void allocator_init(void);

void *k_malloc(REG("d1") size_t size);

void k_free(REG("d1") void *address);

#endif
