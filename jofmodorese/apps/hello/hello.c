// The first program for the new kernel. It also checks what the loader
// must get right: initialised data with a pointer in it (a relocation),
// and BSS that starts as zeros.

#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <syscall.h>
#include <path.h>

static const char *greeting = "Hello from a program on the card!";     // A pointer in DATA: relocated
static int counter = 41;                // DATA: starts as 41
static char zeros[256];                 // BSS: must start as zeros

static void print(const char *s) {
    write(STDOUT_FILENO, s, strlen(s));
}

int main(int argc, char *argv[]) {
    puts(greeting);

    // The arguments, as the shell split them: argv[0] is the name as typed
    for (int i = 0; i < argc; i++) {
        print("argv[");
        char digit[2] = { (char)('0' + (i % 10)), '\0' };
        print(digit);
        print("] = \"");
        print(argv[i]);
        puts("\"");
    }

    bool cleared = true;
    for (unsigned int i = 0; i < sizeof(zeros); i++) {
        if (zeros[i] != 0) {
            cleared = false;
        }
    }
    puts(cleared ? "BSS is zeros: ok" : "BSS is not zeros!");

    counter++;
    puts((counter == 42) ? "DATA was 41: ok" : "DATA was wrong!");

    // Errors the POSIX way: -1, the reason in errno, and perror to show it
    if (open("no-such-file.txt", O_RDONLY) < 0) {
        perror("no-such-file.txt");
    }
    int fd = open("SD0:", O_RDONLY);
    if (lseek(fd, 0, SEEK_END) < 0) {
        perror("lseek SEEK_END");
    }
    close(fd);

    char directory[PATH_SIZE];
    if (sysgetcurrentdirectory(directory, PATH_SIZE) >= 0) {
        print("Current directory: ");
        puts(directory);
    }
    return 7;                   // The exit code the shell gets
}
