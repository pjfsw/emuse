#include "init.h"
#include "scheduler.h"
#include "taskinfo.h"
#include "apps/shell/shell.h"
#include "devices/bios_partition.h"
#include "file_system.h"
#include "bios.h"

// TEST: file system checks, printed straight to the UART through the BIOS

/* Print a signed number in decimal, so error codes match errors.h */
static void test_print_number(int number) {
    char digits[12];
    int count = 0;
    unsigned int value = (number < 0) ? -number : number;
    if (number < 0) {
        bios_putc('-');
    }
    do {
        digits[count++] = '0' + (value % 10);
        value /= 10;
    } while (value != 0);
    while (count > 0) {
        bios_putc(digits[--count]);
    }
}

/* Open path, print the result and what was opened, and close it again */
static void test_open(const char *path) {
    File *file;
    int result = file_open(path, &file);
    bios_puts("open \"");
    bios_puts(path);
    bios_puts("\": ");
    test_print_number(result);
    if (result == 0) {
        bios_puts(file->is_directory ? " directory" : " file, size ");
        if (!file->is_directory) {
            test_print_number(file->size);
        }
        file->ops->close(file);
    }
    bios_puts("\r\n");
}

/* Print the entries of the directory at path */
static void test_list(const char *path) {
    File *directory;
    if (file_open(path, &directory) < 0) {
        return;
    }
    DirectoryEntry entry;
    int result;
    while ((result = directory->ops->read_directory(directory, &entry)) > 0) {
        bios_puts("  ");
        bios_puts(entry.name);
        bios_puts(entry.is_directory ? "/" : "");
        bios_puts("\r\n");
    }
    bios_puts("list \"");
    bios_puts(path);
    bios_puts("\" ended with ");
    test_print_number(result);
    bios_puts("\r\n");
    directory->ops->close(directory);
}

/* Print the contents of the file at path */
static void test_print_file(const char *path) {
    File *file;
    if (file_open(path, &file) < 0) {
        return;
    }
    char buffer[64];
    int length;
    while ((length = file->ops->read(file, buffer, sizeof(buffer))) > 0) {
        for (int i = 0; i < length; i++) {
            bios_putc(buffer[i]);
        }
    }
    bios_puts("\r\n");
    file->ops->close(file);
}

static void test_file_system(int mounted) {
    bios_puts("Volumes mounted: ");
    test_print_number(mounted);
    bios_puts("\r\n");
    test_open("SD0:");              // 0, the root directory
    test_open("sd0:/");             // 0, names ignore case
    test_open("SD0:hej.txt");       // 0, a file of 11 bytes
    test_open("SD0:USR/LOCAL/BIN"); // 0, a directory three levels down
    test_open("SD0:DIR2/..");       // 0, ".." of a directory in the root is the root
    test_open("SD0:c64-manual.txt");    // 0, by its long name...
    test_open("SD0:C64-MA~1.TXT");  // 0, ...and by its 8.3 name
    test_open("SD0:big/MIME.TYPES");    // 0, long names ignore case too
    test_open("SD0:NOPE");          // -2 ENOENT
    test_open("SD0:HEJ.TXT/X");     // -20 ENOTDIR
    test_open("XX0:");              // -2 ENOENT, no such volume
    test_open("/");                 // -22 EINVAL, no volume and no current directory yet
    test_list("SD0:");
    test_list("SD0:TEXT");
    test_list("SD0:System Volume Information");  // Spaces are fine in a long name
    test_print_file("SD0:HEJ.TXT");
}

/*
 * The first task, pid 1, started by scheduler_start: brings up the
 * rest of the system. Runs in supervisor mode, as part of the kernel.
 */
int init_main(void) {
    bios_partition_init();      // Block devices before anything that uses files
    int mounted = file_system_mount_all();  // Then the volumes on them: SD0:, SD1:, ...
    test_file_system(mounted);  // TEST

    Task *shell = schedule_utask("console", shell_main);
    task_set_priority(shell, PRIORITY_HIGH);    // Waits for keys most of the time, answers at once

    // Later: restart the shell when it exits
    while (true) {
        task_sleep(1000);
        scheduler_reap_zombies();   // Frees the stacks of tasks that have exited
    }
    return 0;
}
