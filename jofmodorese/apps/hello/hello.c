// The first program for the new kernel. It also checks what the loader
// must get right: initialised data with a pointer in it (a relocation),
// and BSS that starts as zeros.

#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <syscall.h>
#include <path.h>

static const char *greeting = "Hello from a program on the card!";     // A pointer in DATA: relocated
static int counter = 41;                // DATA: starts as 41
static char zeros[256];                 // BSS: must start as zeros

static void print(const char *s) {
    write(STDOUT_FILENO, s, strlen(s));
}

int main(void) {
    puts(greeting);

    bool cleared = true;
    for (unsigned int i = 0; i < sizeof(zeros); i++) {
        if (zeros[i] != 0) {
            cleared = false;
        }
    }
    puts(cleared ? "BSS is zeros: ok" : "BSS is not zeros!");

    counter++;
    puts((counter == 42) ? "DATA was 41: ok" : "DATA was wrong!");

    char directory[PATH_SIZE];
    if (sysgetcurrentdirectory(directory, PATH_SIZE) >= 0) {
        print("Current directory: ");
        puts(directory);
    }
    return 7;                   // The exit code the shell gets
}
