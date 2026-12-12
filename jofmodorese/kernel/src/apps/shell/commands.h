#ifndef _SHELL_COMMANDS_H
#define _SHELL_COMMANDS_H

// The shell's built-in commands, one file each

/* ps: list the tasks */
void command_ps(void);

/* memtest: fragment the heap and check that the holes are reused */
void command_memtest(void);

/* free: show how much of the heap is used and free */
void command_free(void);

void command_process(void);
#endif
