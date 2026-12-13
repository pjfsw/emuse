#include "init.h"
#include "scheduler.h"
#include "taskinfo.h"
#include "apps/shell/shell.h"
#include "devices/bios_partition.h"
#include "file_system.h"

/*
 * The first task, pid 1, started by scheduler_start: brings up the
 * rest of the system. Runs in supervisor mode, as part of the kernel.
 */
int init_main(void) {
    bios_partition_init();      // Block devices before anything that uses files
    file_system_mount_all();    // Then the volumes on them: SD0:, SD1:, ...
    k_change_directory("SD0:"); // Tasks started from here on begin there. Fails if there is no card

    Task *shell = schedule_utask("console", shell_main);
    task_set_priority(shell, PRIORITY_HIGH);    // Waits for keys most of the time, answers at once

    // Later: restart the shell when it exits
    while (true) {
        task_sleep(1000);
        scheduler_reap_zombies();   // Frees the stacks of tasks that have exited
    }
    return 0;
}
