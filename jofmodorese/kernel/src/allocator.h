#ifndef _ALLOCATOR_H
#define _ALLOCATOR_H

#include "arch.h"
#include "types.h"
#include "memory_info.h"

void allocator_init(void);

void *k_malloc(REG("d1") size_t size);

void k_free(REG("d1") void *address);

/* The SYS_MEMORY_INFO system call: fill in info. Returns 0, or -1 on error */
int k_memory_info(REG("d1") MemoryInfo *info);

#endif
