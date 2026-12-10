#include "shell.h"

#include "types.h"
#include "syscall.h"
#include "string.h"
#include "taskinfo.h"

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

#define PS_CAPACITY 16           /* TaskInfo on the user stack: 20 bytes each */

static const char *state_names[] = {
    [TASK_FREE]     = "FREE",
    [TASK_READY]    = "READY",
    [TASK_RUNNING]  = "RUNNING",
    [TASK_SLEEPING] = "SLEEPING",
    [TASK_BLOCKED]  = "BLOCKED",
    [TASK_ZOMBIE]   = "ZOMBIE",
};

/* Print s, padded with spaces to at least width characters */
static void put_padded(const char *s, int width) {
    sysputs(s);
    for (int n = strlen(s); n < width; n++) {
        sysputc(' ');
    }
}

/* Print n in decimal, right aligned in width characters */
static void put_uint(unsigned int n, int width) {
    char digits[11];            /* 4294967295 and terminator */
    int i = sizeof(digits) - 1;
    digits[i] = '\0';
    do {
        digits[--i] = '0' + n % 10;
        n /= 10;
    } while (n != 0);
    for (int len = sizeof(digits) - 1 - i; len < width; len++) {
        sysputc(' ');
    }
    sysputs(&digits[i]);
}

void ps(void) {
    TaskInfo list[PS_CAPACITY];
    int n = systasklist(list, PS_CAPACITY);
    int shown = n < PS_CAPACITY ? n : PS_CAPACITY;
    sysputs(" ID  STATE     NAME\r\n");
    for (int i = 0; i < shown; i++) {
        put_uint(list[i].id, 3);
        sysputs("  ");
        put_padded(list[i].state <= TASK_ZOMBIE ? state_names[list[i].state] : "?", 10);
        sysputs(list[i].name);
        sysputs("\r\n");
    }
    if (n > shown) {
        sysputs("... ");
        put_uint(n - shown, 0);
        sysputs(" more\r\n");
    }
}

int shell_main(void) {
    char line[LINE_LENGTH];
    sysputs("Shell V0.01\r\n");
    while (true) {
        sysputc('%');           /* Prompt */
        sysputc(' ');
        read_line(line);
        if (line[0] == '\0') {
            continue;           /* Empty line: just a new prompt */
        }
        if (!strcmp("ps",line)) {
            ps();
        } else {
            sysputs("The command you entered is not known\r\n");
        }
        /* Commands go here */
    }
    return 0;
}
