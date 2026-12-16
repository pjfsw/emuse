#include "commands.h"
#include "output.h"

#include "syscall.h"

/* The number in text, or -1 if it is not one */
static int parse_pid(const char *text) {
    int pid = 0;
    const char *digit = text;
    for (; (*digit >= '0') && (*digit <= '9'); digit++) {
        pid = (pid * 10) + (*digit - '0');
    }
    return ((digit == text) || (*digit != '\0')) ? -1 : pid;
}

void command_kill(int argc, char *argv[]) {
    if (argc < 2) {
        print("Usage: kill <pid...>\n");
        return;
    }
    for (int i = 1; i < argc; i++) {
        int pid = parse_pid(argv[i]);
        if (pid < 0) {
            print(argv[i]);
            print(": not a pid\n");
            continue;
        }
        int result = syskill(pid);
        if (result < 0) {
            print_error(argv[i], result);
        }
    }
}
