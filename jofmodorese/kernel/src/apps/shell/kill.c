#include "commands.h"
#include "output.h"

#include "syscall.h"

void command_kill(const char *arguments) {
    int pid = 0;
    const char *digit = arguments;
    for (; (*digit >= '0') && (*digit <= '9'); digit++) {
        pid = (pid * 10) + (*digit - '0');
    }
    if ((digit == arguments) || (*digit != '\0')) {
        print("Usage: kill <pid>\n");
        return;
    }
    int result = syskill(pid);
    if (result < 0) {
        print_error(arguments, result);
    }
}
