#include "shell.h"
#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "string.h"
#include "stdio.h"

#define LINE_LENGTH 64          /* Including terminator */

typedef struct {
    const char *name;
    void (*run)(void);
} Command;

// The built-in commands. A new command is a file of its own, a
// prototype in commands.h and a line here.
static const Command commands[] = {
    { "ps",      command_ps },
    { "memtest", command_memtest },
    { "free",    command_free },
    { "process", command_process },
};

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

/*
 * Read a line into line, echoing as it is typed. Backspace (8 or 127)
 * erases the last character, Enter ends the line. Other control
 * characters are ignored, as are characters beyond the buffer.
 */
static void read_line(char *line) {
    int len = 0;
    while (true) {
        int c = getchar();
        if (c == 8 || c == 127) {
            if (len > 0) {
                len--;
                syswrite(STDOUT, "\b \b", 3);    /* Back, overwrite with a space, back again */
            }
        } else if (c == '\n') {
            putchar('\n');
            line[len] = '\0';
            return;
        } else if (c >= ' ' && c < 127 && len < LINE_LENGTH - 1) {
            line[len++] = c;
            putchar(c);
        }
    }
}

int exiting_task(void) {
    return 0;
}

void command_process(void) {
    int pid = sysspawn("exiting", exiting_task);
    if (pid < 0) {
        puts("No free task slot");
        return;
    }
    print("Started pid ");
    put_uint(pid, 0);
    putchar('\n');
}


/* Run the command called name. Returns false if there is none */
static bool run_command(const char *name) {
    for (unsigned int i = 0; i < COMMAND_COUNT; i++) {
        if (strcmp(commands[i].name, name) == 0) {
            commands[i].run();
            return true;
        }
    }
    return false;
}

int shell_main(void) {
    char line[LINE_LENGTH];
    puts("Jofmodore SE Shell 0.01");

    while (true) {
        print("$ ");            /* Prompt */
        read_line(line);
        if (line[0] == '\0') {
            continue;           /* Empty line: just a new prompt */
        }
        if (!run_command(line)) {
            puts("The command you entered is not known");
        }
    }
    return 0;
}

