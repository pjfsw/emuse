#include "types.h"
#include "syscall.h"
#include "scheduler.h"

typedef void (*syscall_t)(void);       /* Each function takes its own registers */

/*
 * Kernel side of the system calls, indexed by the SYS_* numbers in
 * syscall.h. Called by the trap #0 handler (scheduler_arch.asm) with
 * the argument registers as the user left them.
 */
const syscall_t syscall_table[] = {
    [SYS_EXIT] = (syscall_t)task_exit,
    [SYS_SLEEP] = (syscall_t)task_sleep,
};
const uint32_t syscall_count = sizeof(syscall_table) / sizeof(syscall_table[0]);
