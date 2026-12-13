#ifndef _SHELL_COMMANDS_H
#define _SHELL_COMMANDS_H

// The shell's built-in commands, one file each

/* ps: list the tasks */
void command_ps(const char *arguments);

/* memtest: fragment the heap and check that the holes are reused */
void command_memtest(const char *arguments);

/* free: show how much of the heap is used and free */
void command_free(const char *arguments);

/* process: start a test task, which starts a lister that never stops, and wait for the test task */
void command_process(const char *arguments);

/* read <sector>: show a sector of block device 0, for debugging */
void command_read(const char *arguments);

/* ls [directory]: list a directory, the current one if none is given. Hidden entries are left out */
void command_ls(const char *arguments);

/* cat <file>: print a file */
void command_cat(const char *arguments);

/* cd [directory]: change the current directory, or show it if none is given */
void command_cd(const char *arguments);

/* pwd: show the current directory */
void command_pwd(const char *arguments);

/* kill <pid>: end a task, as kill -9 */
void command_kill(const char *arguments);

/* date [YYYY-MM-DD HH:MM[:SS]]: show the time of day, or set it */
void command_date(const char *arguments);

/* uptime: show the time since boot */
void command_uptime(const char *arguments);

#endif
