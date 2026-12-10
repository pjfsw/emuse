#ifndef SYSCALL_H
#define SYSCALL_H

#include <arch.h>

/*
 * System call numbers, the index in syscall_table (src/syscall.c).
 * Function number in d0, arguments in d1, a1 and d2, result in d0.
 */
#define SYS_EXIT    0
#define SYS_SLEEP   1
#define SYS_GETC    2
#define SYS_PUTC    3
#define SYS_PUTS    4
#define SYS_TASKLIST 5
#define SYS_WRITE   6

/* File descriptors. For now only these, without open/close */
#define STDIN_FILENO    0
#define STDOUT_FILENO   1
#define STDERR_FILENO   2

REG("d0") int syscall0(REG("d0") int nr)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall1(REG("d0") int nr, REG("d1") int arg)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall2(REG("d0") int nr, REG("d1") int arg1, REG("a1") void *arg2)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall3(REG("d0") int nr, REG("d1") int arg1, REG("a1") void *arg2, REG("d2") int arg3)
INLINE_ASM("\ttrap\t#0");

// Exit task
#define sysexit(exit_code) syscall1(SYS_EXIT,(exit_code))

// Sleep for at least ms milliseconds (rounded up to whole timer ticks)
#define syssleep(ms) syscall1(SYS_SLEEP,(ms))

// Wait for a key, returns 0-255 (-1 if the task has no input)
#define sysgetc() syscall0(SYS_GETC)

// Print a character on the task's console
#define sysputc(c) syscall1(SYS_PUTC,(c))

// Print a string on the task's console
#define sysputs(s) syscall1(SYS_PUTS,(int)(s))

// Copy information about up to capacity tasks into buf (TaskInfo, see
// taskinfo.h). Returns the total number of tasks, which can be more
// than capacity: then only the first capacity were copied.
#define systasklist(buf, capacity) syscall2(SYS_TASKLIST,(capacity),(buf))

// Write length bytes to fd (STDOUT_FILENO or STDERR_FILENO for now),
// '\n' becomes "\r\n". Not mixed with other tasks' output. Returns
// length, or -1 on error.
#define syswrite(fd, buffer, length) syscall3(SYS_WRITE,(fd),(void *)(buffer),(length))

#endif
