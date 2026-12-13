#ifndef _LOADER_H
#define _LOADER_H

#include "arch.h"

/*
 * The SYS_RUN system call: load the program in the hunk file at path
 * (see path.h) and start it as a new task, a child of the current one.
 * It starts at the first byte of its first hunk, in user mode, with a0
 * pointing at a copy of arguments and d0 its length, as on the Amiga.
 * An rts from there exits, with d0 as the exit code. Returns the pid,
 * or a negative error code: -ENOENT, -EISDIR, -ENOEXEC for a file that
 * is not a program, -ENOMEM, -EAGAIN, -EIO.
 */
int k_run(REG("d1") const char *path, REG("a1") const char *arguments);

#endif
