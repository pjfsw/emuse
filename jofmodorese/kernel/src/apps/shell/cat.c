#include "commands.h"
#include "output.h"

#include "syscall.h"

#define BUFFER_SIZE 256         // On the user stack

void command_cat(const char *arguments) {
    if (*arguments == '\0') {
        print("Usage: cat <file>\n");
        return;
    }
    int fd = sysopen(arguments);
    if (fd < 0) {
        print_error(arguments, fd);
        return;
    }
    char buffer[BUFFER_SIZE];
    int length;
    while ((length = sysread(fd, buffer, BUFFER_SIZE)) > 0) {
        syswrite(STDOUT, buffer, length);
    }
    if (length < 0) {
        print_error(arguments, length);
    }
    sysclose(fd);
}
