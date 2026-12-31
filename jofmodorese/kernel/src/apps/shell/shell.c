#include "shell.h"
#include "commands.h"
#include "output.h"
#include "line_editor.h"
#include "../../build_date.h"

#include "types.h"
#include "syscall.h"
#include "fcntl.h"
#include "string.h"
#include "stdio.h"
#include "unistd.h"
#include "path.h"
#include "text_style.h"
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
static char previous_line[LINE_LENGTH]; // The last command, for Up in the line editor

// The built-in commands. A new command is a file of its own, a
// prototype in commands.h and a line here.
static const Command commands[] = {
    { "ps",      command_ps },
    { "memtest", command_memtest },
    { "echo",    command_echo },
    { "free",    command_free },
    { "process", command_process },
    { "read",    command_read },
    { "ls",      command_ls },
    { "cat",     command_cat },
    { "cp",      command_cp },
    { "rm",      command_rm },
    { "rename",  command_rename },
    { "protect", command_protect },
    { "mkdir",   command_mkdir },
    { "rmdir",   command_rmdir },
    { "cd",      command_cd },
    { "pwd",     command_pwd },
    { "kill",    command_kill },
    { "date",    command_date },
    { "uptime",  command_uptime },
    { "screen",  command_screen },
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
 * Start the program argv[0] in directory: "", or a path that ends with
 * '/' or ':'. If there is no such file, the name with ".exe" added is tried.
 * Returns its pid, or the error from sysrun: -ENOENT or -EISDIR if there
 * is no such program.
 */
static int start_program_in(const char *directory, char *argv[]) {
    char path[PATH_SIZE];
    if ((strlen(directory) + strlen(argv[0]) + 4) >= PATH_SIZE) {
        return -ENOENT;
    }
    strncpy(path, directory, PATH_SIZE);
    strcat(path, argv[0]);
    int pid = sysrun(path, argv);
    if ((pid == -ENOENT) || (pid == -EISDIR)) {
        strcat(path, ".exe");
        int exe_pid = sysrun(path, argv);
        if (exe_pid != -ENOENT) {
            return exe_pid;
        }
    }
    return pid;
}

// Where programs are looked for when no path is given, in this order: ""
// is the current directory. Later: from a PATH variable
static const char *const program_directories[] = { "", "BIN:" };

#define PROGRAM_DIRECTORY_COUNT (sizeof(program_directories) / sizeof(program_directories[0]))

/* True if name says where the program is: "bin/hello", "SD0:hello" */
static bool has_path(const char *name) {
    while ((*name != '\0') && (*name != '/') && (*name != ':')) {
        name++;
    }
    return *name != '\0';
}

/*
 * Start the program argv[0], from program_directories unless it has a
 * path. Returns its pid, -ENOENT if there is no such program, -EISDIR if
 * there is only a directory with that name, or the error from sysrun.
 */
static int start_program(char *argv[]) {
    if (has_path(argv[0])) {
        return start_program_in("", argv);
    }
    int result = -ENOENT;
    for (unsigned int i = 0; i < PROGRAM_DIRECTORY_COUNT; i++) {
        int pid = start_program_in(program_directories[i], argv);
        if ((pid != -ENOENT) && (pid != -EISDIR)) {
            return pid;         // Started, or there but not a program
        }
        if (pid == -EISDIR) {
            result = pid;       // Keep looking: a program may have the same name
        }
    }
    return result;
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
            optind = 1;             // For getopt: the commands share it, and each has its own options
            commands[i].run(cmd_line->argc, cmd_line->argv);
            return true;
        }
    }
    return run_program(cmd_line->argc, cmd_line->argv);
}

/* The prompt: the current directory, Amiga style, "SD0:text> ". Normal first: a program can have ended in another style */
static void print_prompt(void) {
    char path[PATH_SIZE];
    if (sysgetcurrentdirectory(path, PATH_SIZE) <= 0) {
        path[0] = '\0';
    }
    printf(TEXT_NORMAL TEXT_BOLD "%s>" TEXT_NORMAL " ", path);
}

int shell_main(void) {
    char line[LINE_LENGTH];
    printf("Jofmodore SE New Kernel v0.01, built %s\n", build_date);

    while (true) {
        print_prompt();
        read_line(line, previous_line, LINE_LENGTH);
        if (line[0] == '\0') {
            continue;           /* Empty line: just a new prompt */
        }
        strncpy(previous_line, line, LINE_LENGTH);
        if (!run_command(line, &global_cmd_line)) {
            puts("The command you entered is not known");
        }
    }
    return 0;
}

