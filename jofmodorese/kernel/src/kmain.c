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

    
static WaitQueue queue;

int dummy_task(void) {
    while(1);
    return 0;
}

int kmain(void)
{
    Vectors vectors = {
        .timer_isr = scheduler_isr,
        .trap0_handler = scheduler_trap_handler,
        .trap1_handler = bios_trap_handler,
        .uart_isr = uart_isr
    }; 
    vectors_configure(&vectors);
    console_set_default(serial_init());
    bios_puts("\r\nJofmodore SE kernel\r\n");   
    schedule_utask("a task", dummy_task);
    schedule_utask("another task", dummy_task);
    //schedule_stask("counter", counter_task);
    //schedule_utask("hello world", hello_world_task);
    //schedule_stask("crashing task", crashing_task);
    //schedule_stask("blocked task", blocked_task);
    //schedule_stask("waking task", waking_task);
    Task *shell = schedule_utask("console", shell_main);
    task_set_priority(shell, PRIORITY_HIGH);    /* Waits for keys most of the time, answers at once */
    scheduler_start();
    return 0;
}
