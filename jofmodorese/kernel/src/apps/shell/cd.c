#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "path.h"

void command_cd(const char *arguments) {
    if (*arguments == '\0') {
        command_pwd(arguments);     // As on the Amiga: cd alone shows where you are
        return;
    }
    int result = syschangedirectory(arguments);
    if (result < 0) {
        print_error(arguments, result);
    }
}

void command_pwd(const char *arguments) {
    char path[PATH_SIZE];
    if (sysgetcurrentdirectory(path, PATH_SIZE) >= 0) {
        print(path);
        print("\n");
    }
}
