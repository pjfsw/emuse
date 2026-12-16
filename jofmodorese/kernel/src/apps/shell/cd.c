#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "path.h"

void command_cd(int argc, char *argv[]) {
    if (argc == 1) {
        command_pwd(argc, argv);    // As on the Amiga: cd alone shows where you are
        return;
    }
    if (argc > 2) {
        print(argv[0]);
        print(": too many arguments\n");
        return;
    }
    int result = syschangedirectory(argv[1]);
    if (result < 0) {
        print_error(argv[1], result);
    }
}

void command_pwd(int argc, char *argv[]) {
    char path[PATH_SIZE];
    if (sysgetcurrentdirectory(path, PATH_SIZE) >= 0) {
        print(path);
        print("\n");
    }
}
