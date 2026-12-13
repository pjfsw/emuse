#include "shell.h"
#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "string.h"
#include "stdio.h"
#include "path.h"
#include "directory_entry.h"
#include "errors.h"

#define LINE_LENGTH 64          /* Including terminator */

typedef struct {
    const char *name;
    void (*run)(const char *arguments);    // The rest of the line after the name, "" if none
} Command;

// The built-in commands. A new command is a file of its own, a
// prototype in commands.h and a line here.
static const Command commands[] = {
    { "ps",      command_ps },
    { "memtest", command_memtest },
    { "free",    command_free },
    { "process", command_process },
    { "read",    command_read },
    { "ls",      command_ls },
    { "cat",     command_cat },
    { "cd",      command_cd },
    { "pwd",     command_pwd },
    { "kill",    command_kill },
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

/*
 * A badly behaved background task: lists the root directory over and
 * over, for ever, and prints a line every 100 rounds. Find it with ps,
 * end it with kill.
 */
static int lister_task(void) {
    DirectoryEntry entry;
    for (unsigned int round = 1; ; round++) {
        int fd = sysopen("SD0:");
        while (sysreaddirectory(fd, &entry) > 0) {
        }
        sysclose(fd);
        if ((round % 100) == 0) {
            //print("lister: round ");
            //put_uint(round, 0);
            //putchar('\n');
        }
    }
    return 0;
}

int exiting_task(void) {
    // Starts the lister and exits without waiting for it: it becomes an orphan, a child of init
    int pid = sysspawn("lister", lister_task);
    print("Started lister, pid ");
    put_uint(pid, 0);
    putchar('\n');
    syssleep(500);              // Long enough to see the shell wait
    return 42;                  // So the exit code shows
}

void command_process(const char *arguments) {
    int pid = sysspawn("exiting", exiting_task);
    if (pid < 0) {
        print_error("process", pid);
        return;
    }
    print("Started pid ");
    put_uint(pid, 0);
    print(", waiting...\n");
    int exit_code;
    int result = syswait(pid, &exit_code);
    if (result < 0) {
        print_error("wait", result);
        return;
    }
    print("Pid ");
    put_uint(pid, 0);
    print(" exited with code ");
    put_uint(exit_code, 0);
    putchar('\n');
}


/*
 * Start the program called name: a path, relative to the current
 * directory unless it has a volume or starts with '/'. If there is no
 * such file, name with ".exe" added is tried. Returns its pid, -ENOENT
 * if there is no such program, or the error from sysrun.
 * Later: look in the directories of a PATH variable too.
 */
static int start_program(const char *name, const char *arguments) {
    int pid = sysrun(name, arguments);
    if (pid != -ENOENT) {
        return pid;             // Started, or there but not a program
    }
    char path[PATH_SIZE];
    size_t length = strlen(name);
    if ((length + 4) >= PATH_SIZE) {
        return -ENOENT;
    }
    for (size_t i = 0; i < length; i++) {
        path[i] = name[i];
    }
    path[length] = '\0';
    const char *ending = ".exe";
    for (int i = 0; i < 5; i++) {
        path[length + i] = ending[i];      // With the terminator
    }
    return sysrun(path, arguments);
}

/* Run the program called name and wait for it. False if there is no such program */
static bool run_program(const char *name, const char *arguments) {
    int pid = start_program(name, arguments);
    if (pid == -ENOENT) {
        return false;
    }
    if (pid < 0) {
        print_error(name, pid);
        return true;
    }
    int exit_code;
    if (syswait(pid, &exit_code) < 0) {
        return true;
    }
    if (exit_code == EXIT_KILLED) {
        print(name);
        print(": killed\n");
    } else if (exit_code == EXIT_FAULT) {
        // The kernel has already said what happened
    } else if (exit_code != 0) {
        print(name);
        print(": exit code ");
        if (exit_code < 0) {
            putchar('-');
            exit_code = -exit_code;
        }
        put_uint(exit_code, 0);
        putchar('\n');
    }
    return true;
}

/*
 * Run the command named by the first word of line, with the rest of the
 * line as its arguments: a built-in command, or a program. Returns false
 * if there is neither.
 */
static bool run_command(char *line) {
    char *arguments = line;
    while ((*arguments != '\0') && (*arguments != ' ')) {
        arguments++;
    }
    if (*arguments == ' ') {
        *arguments++ = '\0';       // Ends the name
        while (*arguments == ' ') {
            arguments++;
        }
    }
    for (unsigned int i = 0; i < COMMAND_COUNT; i++) {
        if (strcmp(commands[i].name, line) == 0) {
            commands[i].run(arguments);
            return true;
        }
    }
    return run_program(line, arguments);
}

/* The prompt: the current directory, Amiga style, "SD0:text> " */
static void print_prompt(void) {
    char path[PATH_SIZE];
    if (sysgetcurrentdirectory(path, PATH_SIZE) > 0) {
        print(path);
    }
    print("> ");
}

int shell_main(void) {
    char line[LINE_LENGTH];
    puts("Jofmodore SE Shell 0.01");

    while (true) {
        print_prompt();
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

