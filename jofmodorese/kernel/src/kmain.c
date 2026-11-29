#include "types.h"
#include "bios.h"
#include "vectors.h"
#include "task.h"
#include "scheduler.h"

static int hello_world_task(void) {
    uint32_t n = 0;
    while (n < 0x1ffff) {
        if ((++n & 0x1fff) == 0) {
            bios_puts("hello world\r\n");
            //bios_test_trap0("hello world\r\n");
        }
    }
    return 0;
}

static int counter_task(void) {
    uint32_t counter = 0;
    while (1) {
        if ((++counter & 0xffff) == 0) {
            bios_puts("counter ");
            bios_put_hex32(counter);
            bios_puts("\r\n");
        }
    }
    return 0;
}

static int crashing_task(void) {
    uint8_t *ptr = 0x10000;
    uint32_t count = 0;
    while (1) {
        if ((++count & 0x3ffff) == 0) {
            uint16_t *ptr2 = ptr;
            bios_put_hex16(*ptr2);
            ptr++;
        }
    }
    return 0;
}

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
