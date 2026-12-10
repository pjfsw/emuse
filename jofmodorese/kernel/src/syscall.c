#include "types.h"
#include "syscall.h"
#include "scheduler.h"
#include "console.h"

typedef void (*Syscall)(void);       /* Each function takes its own registers */

/*
 * Kernel side of the system calls, indexed by the SYS_* numbers in
 * syscall.h. Called by the trap #0 handler (scheduler_arch.asm) with
 * the argument registers as the user left them.
 */
const Syscall syscall_table[] = {
    [SYS_EXIT] = (Syscall)task_exit,
    [SYS_SLEEP] = (Syscall)task_sleep,
    [SYS_GETC] = (Syscall)k_getc,
    [SYS_PUTC] = (Syscall)k_putc,
    [SYS_PUTS] = (Syscall)k_puts,
    [SYS_TASKLIST] = (Syscall)task_list,
    [SYS_WRITE] = (Syscall)k_write,
};
const uint32_t syscall_count = sizeof(syscall_table) / sizeof(syscall_table[0]);
