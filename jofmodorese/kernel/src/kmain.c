#include "types.h"
#include "bios.h"
#include "vectors.h"
#include "task.h"
#include "scheduler.h"
#include "syscall.h"
#include "apps/shell.h"
#include "wait_queue.h"
#include "devices/serial.h"
#include "console.h"
#include "allocator.h"

static WaitQueue queue;

int kmain(void)
{
    Vectors vectors = {
        .timer_isr = scheduler_isr,
        .trap0_handler = scheduler_trap_handler,
        .uart_isr = uart_isr
    }; 
    vectors_configure(&vectors);
    console_set_default(serial_init());
    bios_puts("\r\nJofmodore SE kernel\r\n");   
    allocator_init();
    Task *shell = schedule_utask("console", shell_main);
    task_set_priority(shell, PRIORITY_HIGH);    /* Waits for keys most of the time, answers at once */    
    scheduler_start();
    return 0;
}
