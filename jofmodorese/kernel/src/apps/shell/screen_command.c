#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "types.h"
#include "string.h"

void command_screen(int argc, char *argv[]) {
    bool is_on = (argc == 2) && (strcmp(argv[1], "on") == 0);
    bool is_off = (argc == 2) && (strcmp(argv[1], "off") == 0);
    if (!is_on && !is_off) {
        print("Usage: screen <on|off>\n");
        return;
    }
    int result = syssetscreen(is_on);
    if (result < 0) {
        print_error("screen", result);
    }
}
