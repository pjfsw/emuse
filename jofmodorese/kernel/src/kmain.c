#include "types.h"
#include "bios.h"
#include "vectors.h"
#include "task.h"
#include "scheduler.h"
#include "apps/tasktest.h"

int kmain(void)
{
    Vectors vectors = {
        .timer_isr = scheduler_isr,
        .trap0_handler = scheduler_trap_handler,
        .trap1_handler = bios_trap_handler
    }; 
    vectors_configure(&vectors);
    bios_puts("\r\nJofmodore SE kernel\r\n");   
    schedule_stask("counter", counter_task);
    schedule_utask("hello world", hello_world_task);
    schedule_stask("crashing task", crashing_task);
    scheduler_start();
    return 0;
}
