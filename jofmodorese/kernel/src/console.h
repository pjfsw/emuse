#ifndef _CONSOLE_H
#define _CONSOLE_H

#include "arch.h"
#include "types.h"
#include "input.h"

typedef struct Console {
    Input input;
} Console;

extern Console *current_console;

/* A character has been received, called from uart_isr (uart.asm) */
void dispatch_input(REG("d0") uint8_t c);

/* The SYS_GETC system call: input_getc on the input of the current task */
int k_getc(void);

void k_putc(REG("d1") int c);

#endif