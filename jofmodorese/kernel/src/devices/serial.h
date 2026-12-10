#ifndef _SERIAL_H
#define _SERIAL_H

#include "../console.h"

/*
 * The serial console: the UART driver (uart.asm) as a
 * Console. Set up the UART and return the console. Call after
 * vectors_configure, which installs uart_isr.
 */
Console *serial_init(void);

/* The UART interrupt handler (uart.asm) */
void uart_isr(void);

/* Called by uart_isr when there is room in the transmit buffer */
void serial_tx_space(void);

#endif
