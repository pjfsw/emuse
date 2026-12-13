#include "init.h"
#include "scheduler.h"
#include "taskinfo.h"
#include "syscall.h"
#include "apps/shell/shell.h"
#include "devices/bios_partition.h"
#include "file_system.h"

/* Start a shell on the console. Returns its pid, or 0 if there is no free slot or memory */
static int start_shell(void) {
    Task *shell = schedule_utask("console", shell_main);
    if (shell == NULL) {
        return 0;
    }
    task_set_priority(shell, PRIORITY_HIGH);    // Waits for keys most of the time, answers at once
    return shell->id;
}

/*
 * The first task, pid 1, started by scheduler_start: brings up the
 * rest of the system. Runs in supervisor mode, as part of the kernel.
 * Then it collects every task that exits with init as its parent: the
 * shell, which it starts again, and the tasks whose parent has exited.
 */
int init_main(void) {
    bios_partition_init();      // Block devices before anything that uses files
    file_system_mount_all();    // Then the volumes on them: SD0:, SD1:, ...
    k_change_directory("SD0:"); // Tasks started from here on begin there. Fails if there is no card

    int shell_pid = 0;
    while (true) {
        if (shell_pid == 0) {
            shell_pid = start_shell();
            if (shell_pid == 0) {
                task_sleep(1000);   // No room now: try again later
                continue;
            }
        }
        int exit_code;
        int pid = k_wait(WAIT_ANY, &exit_code);  // Sleeps until a child of init exits
        if (pid == shell_pid) {
            shell_pid = 0;      // The shell has exited: start a new one
        }
    }
    return 0;
}
