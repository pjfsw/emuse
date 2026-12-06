#include "shell.h"

#include "types.h"
#include "syscall.h"
#include "string.h"

#define LINE_LENGTH 64          /* Including terminator */

/*
 * Read a line into line, echoing as it is typed. Backspace (8 or 127)
 * erases the last character, Enter ends the line. Other control
 * characters are ignored, as are characters beyond the buffer.
 */
static void read_line(char *line) {
    int len = 0;
    while (true) {
        int c = sysgetc();
        if (c == 8 || c == 127) {
            if (len > 0) {
                len--;
                sysputc(8);     /* Back, overwrite with a space, back again */
                sysputc(' ');
                sysputc(8);
            }
        } else if (c == '\r') {
            sysputc('\r');
            sysputc('\n');
            line[len] = '\0';
            return;
        } else if (c >= ' ' && c < 127 && len < LINE_LENGTH - 1) {
            line[len++] = c;
            sysputc(c);
        }
    }
}

void ps(void) {
    sysputs("ps\r\n");
}

int shell_main(void) {
    char line[LINE_LENGTH];
    sysputs("Shell V0.01\r\n");
    while (true) {
        sysputc('%');           /* Prompt */
        sysputc(' ');
        read_line(line);
        if (!strcmp("ps",line)) {
            ps();
        } else {
            sysputs("Command not found\r\n");
        }
        /* Commands go here */
    }
    return 0;
}
