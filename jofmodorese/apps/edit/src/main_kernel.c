// Startup for the new kernel (edit.exe): crt0 has kept the arguments.

#include <arguments.h>

#define FILE_NAME_LENGTH 128    // As the legacy shell's startup block

int editMain(char *inputFile);

int main(void) {
    static char inputFile[FILE_NAME_LENGTH];
    const char *argument = program_arguments;
    while (*argument == ' ') {
        argument++;
    }
    int length = 0;
    while ((argument[length] != '\0') && (length < (FILE_NAME_LENGTH - 1))) {
        inputFile[length] = argument[length];
        length++;
    }
    while ((length > 0) && (inputFile[length - 1] == ' ')) {
        length--;               // The shell may leave spaces at the end
    }
    inputFile[length] = '\0';
    return editMain(inputFile);
}
