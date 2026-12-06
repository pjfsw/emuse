#include <types.h>
#include "bios.h"
#include "syscall.h"

int hello_world_task(void) {
    uint32_t n = 0;
    while (n < 5) {
        syssleep(2000);
        bios_puts("hello world...\r\n");
        n++;
    }
    bios_puts("hello world exiting\r\n");
    return 0;
}

int counter_task(void) {
    uint32_t counter = 0;
    while (1) {
        syssleep(3000);
        bios_puts("a counting task: ");
        bios_put_hex32(counter++);
        bios_puts("\r\n");
    }
    return 0;
}
/*
int crashing_task(void) {
    uint8_t *ptr = 0x10000;
    while (1) {
        syssleep(1000);
        uint16_t *ptr2 = ptr;
        bios_put_hex16(*ptr2);
        ptr++;
    }
    return 0;
}*/
