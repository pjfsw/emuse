#ifndef _ALLOCATOR_H
#define _ALLOCATOR_H

#include "arch.h"
#include "types.h"
#include "memory_info.h"

void allocator_init(void);

/* The SYS_MALLOC system call: allocate size bytes for the running task */
void *k_malloc(REG("d1") size_t size);

/* The SYS_FREE system call: free a block of the running task */
void k_free(REG("d1") void *address);

/*
 * Allocate size bytes owned by the kernel, for memory that must outlive
 * the running task, such as the stacks of a task it creates. Returns
 * NULL if there is no room. Takes the allocator's mutex: not with
 * interrupts disabled.
 */
void *allocate_kernel(size_t size);

/* Free a block from allocate_kernel. Not with interrupts disabled */
void free_kernel(void *address);

/*
 * Allocate size bytes owned by task owner (a pid), as if it had called
 * malloc itself: freed when that task exits. For the loader, which
 * allocates a program's memory before its task runs. Returns NULL if
 * there is no room. Not with interrupts disabled.
 */
void *allocate_for_task(size_t size, uint16_t owner);

/* Free a block that belongs to owner. Not with interrupts disabled */
void free_for_task(void *address, uint16_t owner);

/* Loaded drivers own memory too: owners from here on are theirs, not pids */
#define OWNER_DRIVERS 0xFFF0

/*
 * Free every block that owner (a pid) allocated. Called when a task
 * exits, so memory it did not free is not lost. Takes the allocator's
 * mutex: not with interrupts disabled.
 */
void allocator_free_all(uint16_t owner);

/* The SYS_MEMORY_INFO system call: fill in info. Returns 0, or -EINVAL if info is NULL */
int k_memory_info(REG("d1") MemoryInfo *info);

#endif
