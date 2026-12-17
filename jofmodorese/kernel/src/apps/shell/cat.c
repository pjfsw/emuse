#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "fcntl.h"

#define BUFFER_SIZE 256         // On the user stack

/* Print the file at path */
static void print_file(const char *path) {
    int fd = sysopen(path, O_RDONLY);
    if (fd < 0) {
        print_error(path, fd);
        return;
    }
    char buffer[BUFFER_SIZE];
    int length;
    while ((length = sysread(fd, buffer, BUFFER_SIZE)) > 0) {
        syswrite(STDOUT, buffer, length);
    }
    if (length < 0) {
        print_error(path, length);
    }
    sysclose(fd);
}

void command_cat(int argc, char *argv[]) {
    if (argc < 2) {
        print("Usage: cat <file...>\n");
        return;
    }
    for (int i = 1; i < argc; i++) {
        print_file(argv[i]);
    }
}
