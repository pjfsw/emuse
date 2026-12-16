#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "stdio.h"
#include "memory_info.h"

#define COLUMN_WIDTH 10

void command_free(int argc, char *argv[]) {
    MemoryInfo info;
    if (sysmemoryinfo(&info) != 0) {
        puts("No memory information");
        return;
    }
    puts("     total      used      free   largest");
    put_uint(info.total, COLUMN_WIDTH);
    put_uint(info.total - info.free, COLUMN_WIDTH);
    put_uint(info.free, COLUMN_WIDTH);
    put_uint(info.largest_free, COLUMN_WIDTH);
    putchar('\n');
    print("Blocks: ");
    put_uint(info.used_blocks, 0);
    print(" used, ");
    put_uint(info.free_blocks, 0);
    puts(" free");
}
