#ifndef _MEMORY_INFO_H
#define _MEMORY_INFO_H

#include <stdint.h>

/*
 * The public view of the heap, filled in by sysmemoryinfo. Byte counts
 * include the allocator's block headers, except largest_free.
 */
typedef struct {
    uint32_t total;             // Heap size
    uint32_t free;              // Free bytes
    uint32_t largest_free;      // Largest single allocation that can succeed now
    uint32_t used_blocks;
    uint32_t free_blocks;
} MemoryInfo;

#endif
