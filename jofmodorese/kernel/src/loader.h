#ifndef _LOADER_H
#define _LOADER_H

#include "arch.h"

/*
 * The SYS_RUN system call: load the program in the hunk file at path
 * (see path.h) and start it as a new task, a child of the current one,
 * with the words in argv (NULL-terminated, argv[0] its name as typed).
 * They are copied into the program's memory. It starts at the first
 * byte of its first hunk, in user mode, with d0 = argc and a0 = argv,
 * as execve does. An rts from there exits, with d0 as the exit code.
 * Returns the pid, or a negative error code: -ENOENT, -EISDIR, -ENOEXEC
 * for a file that is not a program, -E2BIG, -ENOMEM, -EAGAIN, -EIO.
 */
int k_run(REG("d1") const char *path, REG("a1") char *const argv[]);

#endif
