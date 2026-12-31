#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "types.h"
#include "directory_entry.h"

/*
 * Turn "-w", "+h", "+wh" into attributes, and in mask which of them to
 * change. 'w' is the right to write, so taking it away makes a file
 * read-only. Returns false if it is something else.
 */
static bool parse_change(const char *change, int *attributes, int *mask) {
    bool is_added = (change[0] == '+');
    if ((!is_added && (change[0] != '-')) || (change[1] == '\0')) {
        return false;
    }
    *attributes = 0;
    *mask = 0;
    for (const char *letter = change + 1; *letter != '\0'; letter++) {
        if (*letter == 'w') {
            *mask |= FILE_READ_ONLY;
            *attributes |= is_added ? 0 : FILE_READ_ONLY;
        } else if (*letter == 'h') {
            *mask |= FILE_HIDDEN;
            *attributes |= is_added ? FILE_HIDDEN : 0;
        } else {
            return false;
        }
    }
    return true;
}

void command_protect(int argc, char *argv[]) {
    int attributes;
    int mask;
    if ((argc < 3) || !parse_change(argv[1], &attributes, &mask)) {
        print("Usage: protect <-w|+w|-h|+h> <file...>\n");
        print("  -w  read-only      +w  can be written\n");
        print("  +h  hidden         -h  not hidden\n");
        return;
    }
    for (int i = 2; i < argc; i++) {
        int result = syssetattributes(argv[i], attributes, mask);
        if (result < 0) {
            print_error(argv[i], result);
        }
    }
}
