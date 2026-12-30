#include "commands.h"
#include "output.h"

#include "syscall.h"

void command_rename(int argc, char *argv[]) {
    if (argc != 3) {
        print("Usage: rename <file or directory> <new name>\n");
        return;
    }
    int result = sysrename(argv[1], argv[2]);
    if (result < 0) {
        // Both names: the error can be about either of them
        print(argv[1]);
        print(" -> ");
        print_error(argv[2], result);
    }
}
