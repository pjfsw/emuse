#include "allocator.h"
#include "bios.h"
#include "panic.h"
#include "mutex.h"

#define RESERVED_BIOS_STACK_SIZE 4096

static void *heap;
static size_t heap_size;
static Mutex lock;

#define BLOCK_USED 0xA110
#define BLOCK_FREE 0xF4EE

typedef struct {
    uint32_t size;
    uint16_t owner;
    uint16_t magic;
} MemBlock;

/* Rounds down to a multiple of the header size (a power of two) */
static const size_t size_mask = ~(sizeof(MemBlock) - 1);

/* The block that starts the given number of bytes after this one */
static inline MemBlock *advance_block(MemBlock *block, size_t bytes) {
    return (MemBlock *)((char *)block + bytes);
}

/* Turn this memory into a free block of the given size */
static inline void set_free_block(MemBlock *block, size_t size) {
    block->owner = 0;
    block->size = size;
    block->magic = BLOCK_FREE;
}

void allocator_init(void) {
    heap_size = (bios_mem_avail() - RESERVED_BIOS_STACK_SIZE) & size_mask;
    heap = bios_mem_alloc(heap_size);
    if (heap == NULL) {
        panic("Heap allocation failed!");
    }
    set_free_block(heap, heap_size);
}

void *k_malloc(REG("d1") size_t size) {
    if ((size == 0) || (size >= heap_size)) {
        return NULL;
    }
    mutex_lock(&lock);

    size_t needed_size = (size + (sizeof(MemBlock)<<1) - 1) & size_mask;
    size_t best_size = 0xffffffff;
    MemBlock *block = heap;
    MemBlock *end = advance_block(heap, heap_size);
    MemBlock *candidate = NULL;
    while (block < end) {
        if (block->magic == BLOCK_FREE) {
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
        candidate->owner = 1; // TODO use PID when implemented!
        if (remaining_size > sizeof(MemBlock)) {
            candidate->size = needed_size;
            set_free_block(block, remaining_size);
        }
        candidate = advance_block(candidate, sizeof(MemBlock));
    }
    mutex_unlock(&lock);
    return candidate;
}

void k_free(REG("d1") void *addr) {
    mutex_lock(&lock);
    bios_puts("Free called for address: ");
    bios_put_hex32((uint32_t)addr);
    bios_puts("\r\n");
    mutex_unlock(&lock);
}

