#include "shell.h"
#include "commands.h"
#include "output.h"
#include "line_editor.h"

#include "types.h"
#include "syscall.h"
#include "fcntl.h"
#include "string.h"
#include "stdio.h"
#include "path.h"
#include "directory_entry.h"
#include "errors.h"

#define LINE_LENGTH 64          /* Including terminator */
#define MAX_ARGUMENTS 16

typedef struct {
    const char *name;
    void (*run)(int argc, char *argv[]);   // As main: argv[0] is the command's name, argv[argc] is NULL
} Command;

typedef struct {
   char cmd_line[LINE_LENGTH];
   int argc;
   char *argv[MAX_ARGUMENTS+1];         // One more for the NULL after the last word
} CommandLine;

static CommandLine global_cmd_line;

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
    { "rm",      command_rm },
    { "mkdir",   command_mkdir },
    { "rmdir",   command_rmdir },
    { "cd",      command_cd },
    { "pwd",     command_pwd },
    { "kill",    command_kill },
    { "date",    command_date },
    { "uptime",  command_uptime },
};

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

/*
 * A badly behaved background task: lists the root directory over and
 * over, for ever, and prints a line every 100 rounds. Find it with ps,
 * end it with kill.
 */
static int lister_task(void) {
    DirectoryEntry entry;
    for (unsigned int round = 1; ; round++) {
        int fd = sysopen("SD0:", O_RDONLY);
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

void command_process(int argc, char *argv[]) {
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
static int start_program(char *argv[]) {
    int pid = sysrun(argv[0], argv);
    if (pid != -ENOENT) {
        return pid;             // Started, or there but not a program
    }
    char path[PATH_SIZE];
    char *name = argv[0];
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
    return sysrun(path, argv);
}

/* Run the program called name and wait for it. False if there is no such program */
static bool run_program(int argc, char *argv[]) {
    char *name = argv[0];
    int pid = start_program(argv);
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
static bool run_command(char *line, CommandLine *cmd_line) {
    cmd_line->argc = 0;
    strncpy(cmd_line->cmd_line, line, LINE_LENGTH);

    char *arguments = cmd_line->cmd_line;
    bool in_argument = false;
    char argument_end_char = ' ';

    while (*arguments != '\0') {
        if (!in_argument) {   
            if (*arguments != ' ') {   
                if (cmd_line->argc == MAX_ARGUMENTS) {
                    print("Too many arguments\n");
                    return true;
                }
                if ((*arguments == '"') || (*arguments == '\'')) {
                    argument_end_char = *arguments;
                    cmd_line->argv[cmd_line->argc] = arguments +1;                
                } else {
                    argument_end_char = ' ';
                    cmd_line->argv[cmd_line->argc] = arguments;                
                }
                in_argument = true;
            }
        } else if (*arguments == argument_end_char) {
            cmd_line->argc++;
            *arguments = '\0';
            in_argument = false;
        }
        arguments++;
    }
    if (in_argument) {
        cmd_line->argc++;
        *arguments = '\0';
        in_argument = false;
    }
    cmd_line->argv[cmd_line->argc] = NULL;      // The end of the list, as sysrun needs it
    if (cmd_line->argc == 0) {
        return true;
    }
    for (unsigned int i = 0; i < COMMAND_COUNT; i++) {
        if (strcmp(commands[i].name, cmd_line->argv[0]) == 0) {
            commands[i].run(cmd_line->argc, cmd_line->argv);
            return true;
        }
    }
    return run_program(cmd_line->argc, cmd_line->argv);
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
        read_line(line, LINE_LENGTH);
        if (line[0] == '\0') {
            continue;           /* Empty line: just a new prompt */
        }
        if (!run_command(line, &global_cmd_line)) {
            puts("The command you entered is not known");
        }
    }
    return 0;
}

