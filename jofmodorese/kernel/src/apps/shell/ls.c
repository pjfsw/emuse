#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "directory_entry.h"

#define SIZE_WIDTH  10

void command_ls(const char *arguments) {
    const char *path = arguments;   // "" is the current directory
    int fd = sysopen(path);
    if (fd < 0) {
        print_error((*path != '\0') ? path : ".", fd);
        return;
    }
    DirectoryEntry entry;
    int result;
    while ((result = sysreaddirectory(fd, &entry)) > 0) {
        if (entry.is_hidden) {
            continue;           // Later: shown with -a, once the shell splits arguments
        }
        if (entry.is_directory) {
            put_padded("", SIZE_WIDTH - 3);
            print("Dir");
        } else {
            put_uint(entry.size, SIZE_WIDTH);
        }
        print("  ");
        print(entry.name);
        print("\n");
    }
    if (result < 0) {
        print_error((*path != '\0') ? path : ".", result);
    }
    sysclose(fd);
}
