#ifndef _SHELL_COMMANDS_H
#define _SHELL_COMMANDS_H

// The shell's built-in commands, one file each. Each gets the words of the
// command line as main does: argv[0] is the command's name, argv[argc] is NULL

/* ps: list the tasks */
void command_ps(int argc, char *argv[]);

/* memtest: fragment the heap and check that the holes are reused */
void command_memtest(int argc, char *argv[]);

/* free: show how much of the heap is used and free */
void command_free(int argc, char *argv[]);

/* process: start a test task, which starts a lister that never stops, and wait for the test task */
void command_process(int argc, char *argv[]);

/* read <sector>: show a sector of block device 0, for debugging */
void command_read(int argc, char *argv[]);

/* ls [-a] [directory...]: list directories, the current one if none is given. -a: also hidden entries */
void command_ls(int argc, char *argv[]);

/* cat <file...>: print files, one after another */
void command_cat(int argc, char *argv[]);

void command_echo(int argc, char *argv[]);

void command_cp(int argc, char *argv[]);

/* rm <file...>: remove files */
void command_rm(int argc, char *argv[]);

/* rename <file or directory> <new name>: rename it, or move it on the same volume (the new name with its path) */
void command_rename(int argc, char *argv[]);

/* protect <-w|+w|-h|+h> <file...>: make files read-only (-w) or not (+w), hidden (+h) or not (-h) */
void command_protect(int argc, char *argv[]);

/* mkdir <directory...>: create directories */
void command_mkdir(int argc, char *argv[]);

/* rmdir <directory...>: remove empty directories */
void command_rmdir(int argc, char *argv[]);

/* cd [directory]: change the current directory, or show it if none is given */
void command_cd(int argc, char *argv[]);

/* pwd: show the current directory */
void command_pwd(int argc, char *argv[]);

/* kill <pid...>: end tasks, as kill -9 */
void command_kill(int argc, char *argv[]);

/* date [YYYY-MM-DD HH:MM[:SS]]: show the time of day, or set it (two words) */
void command_date(int argc, char *argv[]);

/* screen <on|4x10|6x8|6x10|off>: show the console on the graphics card too, on is with the 4x10 font */
void command_screen(int argc, char *argv[]);

/* uptime: show the time since boot */
void command_uptime(int argc, char *argv[]);

#endif
