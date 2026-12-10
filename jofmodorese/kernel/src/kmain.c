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


int blocked_task(void) {
    wait_on(&queue);
    bios_puts("I am awake now!\r\n");
    return 0;
}

int waking_task(void) {
    syssleep(1000);
    wake_up_next(&queue);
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
    //schedule_stask("counter", counter_task);
    //schedule_utask("hello world", hello_world_task);
    //schedule_stask("crashing task", crashing_task);
    //schedule_stask("blocked task", blocked_task);
    //schedule_stask("waking task", waking_task);
    schedule_utask("console", shell_main);
    scheduler_start();
    return 0;
}
