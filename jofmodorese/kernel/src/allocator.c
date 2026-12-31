#include "allocator.h"
#include "bios.h"
#include "panic.h"
#include "mutex.h"
#include "scheduler.h"
#include "errors.h"

#define RESERVED_BIOS_STACK_SIZE 4096

#define BLOCK_USED 0xA110
#define BLOCK_FREE 0xF4EE

#define OWNER_KERNEL 0          // Free blocks, and blocks allocated before the scheduler runs

typedef struct {
    uint32_t size;
    uint16_t owner;
    uint16_t magic;
} MemBlock;

static MemBlock *heap;
static size_t heap_size;
static Mutex lock;

// Rounds down to a multiple of the header size (a power of two)
static const size_t size_mask = ~(sizeof(MemBlock) - 1);

/* The block that starts the given number of bytes after this one */
static inline MemBlock *advance_block(MemBlock *block, size_t bytes) {
    return (MemBlock *)((char *)block + bytes);
}

/* Turn this memory into a free block of the given size */
static inline void set_free_block(MemBlock *block, size_t size) {
    block->owner = OWNER_KERNEL;
    block->size = size;
    block->magic = BLOCK_FREE;
}

/* The pid of the running task, or OWNER_KERNEL before the scheduler has started */
static uint16_t current_owner(void) {
    return (current != NULL) ? current->id : OWNER_KERNEL;
}

/* Grow this free block with the free blocks right after it, up to end */
static void merge_free_blocks(MemBlock *block, MemBlock *end) {
    MemBlock *next = advance_block(block, block->size);
    while ((next < end) && (next->magic == BLOCK_FREE)) {
        block->size += next->size;
        next = advance_block(next, next->size);
    }
}

void allocator_init(void) {
    heap_size = (bios_mem_avail() - RESERVED_BIOS_STACK_SIZE) & size_mask;
    heap = bios_mem_alloc(heap_size);
    if (heap == NULL) {
        panic("Heap allocation failed!");
    }
    set_free_block(heap, heap_size);
}

/* Allocate size bytes for owner. Returns NULL if there is no room */
static void *allocate(size_t size, uint16_t owner) {
    if ((size == 0) || (size >= heap_size)) {
        return NULL;
    }
    size_t needed_size = (size + (sizeof(MemBlock)<<1) - 1) & size_mask;
    size_t best_size = 0xffffffff;
    MemBlock *block = heap;
    MemBlock *end = advance_block(heap, heap_size);
    MemBlock *candidate = NULL;
    mutex_lock(&lock);
    while (block < end) {
        if (block->magic == BLOCK_FREE) {
            merge_free_blocks(block, end);
            if (block->size == needed_size) {
                candidate = block;
                break;
            } else if ((block->size > needed_size) && (block->size < best_size)) {
                candidate = block;
                best_size = block->size;
            }
        }
        block = advance_block(block, block->size);
    }
    if (candidate != NULL) {
        block = advance_block(candidate, needed_size);
        size_t remaining_size = candidate->size - needed_size;
        candidate->magic = BLOCK_USED;
        candidate->owner = owner;
        if (remaining_size > sizeof(MemBlock)) {
            candidate->size = needed_size;
            set_free_block(block, remaining_size);
        }
        candidate = advance_block(candidate, sizeof(MemBlock));
    }
    mutex_unlock(&lock);
    return candidate;
}

/* Free the block at addr if owner has it, otherwise do nothing */
static void release(void *addr, uint16_t owner) {
    if (addr == NULL) {                         // free(NULL) does nothing, as in standard C
        return;
    }
    MemBlock *block = (MemBlock *)addr - 1;     // The header is right before the user's memory
    MemBlock *end = advance_block(heap, heap_size);
    if ((block < heap) || (block >= end)) {    // Not inside the heap
        return;
    }
    if (((uint32_t)addr & (sizeof(MemBlock) - 1)) != 0) {   // Every block is a multiple of the header size
        return;
    }

    mutex_lock(&lock);
    if ((block->magic == BLOCK_USED) && (block->owner == owner)) {  // Only the owner's blocks
        set_free_block(block, block->size);
    }
    mutex_unlock(&lock);
}

void *k_malloc(REG("d1") size_t size) {
    return allocate(size, current_owner());
}

void k_free(REG("d1") void *addr) {
    release(addr, current_owner());
}

void *allocate_kernel(size_t size) {
    return allocate(size, OWNER_KERNEL);
}

void free_kernel(void *addr) {
    release(addr, OWNER_KERNEL);
}

void *allocate_for_task(size_t size, uint16_t owner) {
    return allocate(size, owner);
}

void free_for_task(void *addr, uint16_t owner) {
    release(addr, owner);
}

void allocator_free_all(uint16_t owner) {
    MemBlock *block = heap;
    MemBlock *end = advance_block(heap, heap_size);
    mutex_lock(&lock);
    while (block < end) {
        if ((block->magic == BLOCK_USED) && (block->owner == owner)) {
            set_free_block(block, block->size);     // Merged by the next walk
        }
        block = advance_block(block, block->size);
    }
    mutex_unlock(&lock);
}

int k_memory_info(REG("d1") MemoryInfo *info) {
    if (info == NULL) {
        return -EINVAL;
    }
    MemoryInfo result = { 0 };
    result.total = heap_size;
    MemBlock *block = heap;
    MemBlock *end = advance_block(heap, heap_size);
    mutex_lock(&lock);
    while (block < end) {
        if (block->magic == BLOCK_FREE) {
            merge_free_blocks(block, end);      // So the numbers show the real holes
            result.free += block->size;
            result.free_blocks++;
            if ((block->size - sizeof(MemBlock)) > result.largest_free) {
                result.largest_free = block->size - sizeof(MemBlock);
            }
        } else {
            result.used_blocks++;
        }
        block = advance_block(block, block->size);
    }
    mutex_unlock(&lock);
    *info = result;
    return 0;
}

