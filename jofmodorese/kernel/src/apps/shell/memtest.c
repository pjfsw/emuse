#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "stdio.h"

#define MAP_CELL    8           // Bytes per character in the heap map
#define MAP_WIDTH   40          // Characters in the heap map: 320 bytes
#define TEST_BLOCKS 11          // A-H, then X, Y and Z

typedef struct {
    char name;
    char *address;              // NULL when not allocated
    int size;                   // Bytes asked for
} TestBlock;

/*
 * Bytes a block takes in the heap: the size plus the allocator's
 * 8-byte header, rounded up to a multiple of 8. This test knows how
 * the allocator works inside, a real program would not.
 */
static int heap_bytes(int size) {
    return (size + 8 + 7) & ~7;
}

/*
 * Print title and a map of the test blocks, one character per 8 bytes
 * counted from base. Each block shows as its letter, including its
 * header. A dot is memory that no test block holds: free, or not yet
 * merged.
 */
static void show_map(const char *title, TestBlock *blocks, char *base) {
    char map[MAP_WIDTH + 1];
    for (int i = 0; i < MAP_WIDTH; i++) {
        map[i] = '.';
    }
    map[MAP_WIDTH] = '\0';
    for (int b = 0; b < TEST_BLOCKS; b++) {
        if (blocks[b].address == NULL) {
            continue;
        }
        unsigned int first = (unsigned int)(blocks[b].address - base) / MAP_CELL;
        unsigned int cells = (unsigned int)heap_bytes(blocks[b].size) / MAP_CELL;
        for (unsigned int i = first; (i < (first + cells)) && (i < MAP_WIDTH); i++) {
            map[i] = blocks[b].name;
        }
    }
    puts(title);
    print("  |");
    print(map);
    puts("|");
}

/* Print what was expected and whether the allocator did it */
static void expect(const char *what, char *actual, char *expected) {
    print("  ");
    print(what);
    puts((actual == expected) ? ": ok" : ": FAILED");
}

/* Allocate and free a block, recording it in blocks */
static void test_alloc(TestBlock *blocks, int index, int size) {
    blocks[index].size = size;
    blocks[index].address = sysmalloc(size);
}

static void test_free(TestBlock *blocks, int index) {
    sysfree(blocks[index].address);
    blocks[index].address = NULL;
}

/*
 * Build up fragmentation and check that the allocator reuses the holes:
 * best fit picks the smallest hole that fits, neighbouring free blocks
 * merge, and freeing everything gives one block again.
 */
void command_memtest(int argc, char *argv[]) {
    TestBlock blocks[TEST_BLOCKS];
    for (int b = 0; b < TEST_BLOCKS; b++) {
        blocks[b].name = (b < 8) ? ('A' + b) : ('X' + (b - 8));
        blocks[b].address = NULL;
        blocks[b].size = 0;
    }

    for (int b = 0; b < 8; b++) {
        test_alloc(blocks, b, 24);
    }
    char *base = blocks[0].address;
    if (base == NULL) {
        puts("No memory");
        return;
    }
    show_map("Eight blocks of 24 bytes, 32 in the heap:", blocks, base);

    char *hole_d = blocks[3].address;
    char *hole_g = blocks[6].address;
    test_free(blocks, 3);
    test_free(blocks, 4);
    test_free(blocks, 6);
    show_map("Freed D, E and G:", blocks, base);

    test_alloc(blocks, 8, 24);
    show_map("X, 24 bytes:", blocks, base);
    expect("X goes in G's hole, the smallest that fits", blocks[8].address, hole_g);

    test_alloc(blocks, 9, 56);
    show_map("Y, 56 bytes:", blocks, base);
    expect("Y fills D and E, merged into one hole", blocks[9].address, hole_d);

    for (int b = 0; b < TEST_BLOCKS; b++) {
        if (blocks[b].address != NULL) {
            test_free(blocks, b);
        }
    }
    test_alloc(blocks, 10, 200);
    show_map("Freed everything, then Z, 200 bytes:", blocks, base);
    expect("Z starts where A did", blocks[10].address, base);
    test_free(blocks, 10);
}
