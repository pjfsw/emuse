#include "commands.h"
#include "output.h"

#include "syscall.h"

void command_rm(int argc, char *argv[]) {
    if (argc < 2) {
        print("Usage: rm <file...>\n");
        return;
    }
    for (int i = 1; i < argc; i++) {
        int result = sysunlink(argv[i]);
        if (result < 0) {
            print_error(argv[i], result);
        }
    }
}
