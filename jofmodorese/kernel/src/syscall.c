#include "types.h"
#include "syscall.h"
#include "scheduler.h"
#include "console.h"
#include "allocator.h"
#include "block_device.h"
#include "file_descriptor.h"
#include "file_system.h"
#include "loader.h"
#include "clock.h"
#include "loaded_driver.h"

typedef void (*Syscall)(void);       /* Each function takes its own registers */

/*
 * Kernel side of the system calls, indexed by the SYS_* numbers in
 * syscall.h. Called by the trap #0 handler (scheduler_arch.asm) with
 * the argument registers as the user left them.
 */
const Syscall syscall_table[] = {
    [SYS_EXIT] = (Syscall)task_exit,
    [SYS_SLEEP] = (Syscall)task_sleep,
    [SYS_READ] = (Syscall)k_read,
    [SYS_TASKLIST] = (Syscall)task_list,
    [SYS_WRITE] = (Syscall)k_write,
    [SYS_MALLOC] = (Syscall)k_malloc,
    [SYS_FREE] = (Syscall)k_free,
    [SYS_MEMORY_INFO] = (Syscall)k_memory_info,
    [SYS_SPAWN] = (Syscall)task_spawn,
    [SYS_READ_SECTOR] = (Syscall)k_read_sector,
    [SYS_OPEN] = (Syscall)k_open,
    [SYS_CLOSE] = (Syscall)k_close,
    [SYS_READ_DIRECTORY] = (Syscall)k_read_directory,
    [SYS_SEEK] = (Syscall)k_seek,
    [SYS_CHANGE_DIRECTORY] = (Syscall)k_change_directory,
    [SYS_GET_CURRENT_DIRECTORY] = (Syscall)k_get_current_directory,
    [SYS_WAIT] = (Syscall)k_wait,
    [SYS_KILL] = (Syscall)k_kill,
    [SYS_RUN] = (Syscall)k_run,
    [SYS_UPTIME] = (Syscall)k_uptime,
    [SYS_TIME] = (Syscall)k_time,
    [SYS_SET_TIME] = (Syscall)k_set_time,
    [SYS_UNLINK] = (Syscall)k_unlink,
    [SYS_MAKE_DIRECTORY] = (Syscall)k_make_directory,
    [SYS_REMOVE_DIRECTORY] = (Syscall)k_remove_directory,
    [SYS_INPUT_WAITING] = (Syscall)k_input_waiting,
    [SYS_UPTIME_MILLISECONDS] = (Syscall)k_uptime_milliseconds,
    [SYS_RENAME] = (Syscall)k_rename,
    [SYS_READ_RAW] = (Syscall)k_read_raw,
    [SYS_SET_ATTRIBUTES] = (Syscall)k_set_attributes,
    [SYS_STAT] = (Syscall)k_stat,
    [SYS_SET_MODIFIED] = (Syscall)k_set_modified,
    [SYS_LOAD_DEVICE] = (Syscall)k_load_device,
    [SYS_UNLOAD_DEVICE] = (Syscall)k_unload_device,
    [SYS_CONTROL_DEVICE] = (Syscall)k_control_device
};
const uint32_t syscall_count = sizeof(syscall_table) / sizeof(syscall_table[0]);
