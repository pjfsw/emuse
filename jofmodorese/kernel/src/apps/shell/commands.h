#ifndef _SHELL_COMMANDS_H
#define _SHELL_COMMANDS_H

// The shell's built-in commands, one file each

/* ps: list the tasks */
void command_ps(const char *arguments);

/* memtest: fragment the heap and check that the holes are reused */
void command_memtest(const char *arguments);

/* free: show how much of the heap is used and free */
void command_free(const char *arguments);

/* process: start a test task */
void command_process(const char *arguments);

/* read <sector>: show a sector of block device 0, for debugging */
void command_read(const char *arguments);

/* ls [directory]: list a directory, SD0: if none is given */
void command_ls(const char *arguments);

/* cat <file>: print a file */
void command_cat(const char *arguments);

#endif
