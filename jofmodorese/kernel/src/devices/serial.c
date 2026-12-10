#include "serial.h"
#include "../scheduler.h"
#include "../irq.h"

/* uart.asm */
void uart_init(void);
int  uart_tx_write(REG("a1") const char *buffer, REG("d0") int length);  /* Bytes copied, 0 if full, interrupts off */
void uart_rts_on(REG("a0") CharDevice *device);
void uart_rts_off(REG("a0") CharDevice *device);

#define SERIAL_WRITE_CHUNK 64   /* Most bytes copied per interrupts-off section */

static WaitQueue tx_queue;      /* Tasks waiting for room in the transmit buffer */

/*
 * Only from task context: waits when the transmit buffer is full.
 * Copies in chunks, so that interrupts are never off for long.
 */
static void serial_write(REG("a0") CharDevice *device, REG("a1") const char *buffer, REG("d0") int length) {
    while (length > 0) {
        int chunk = length < SERIAL_WRITE_CHUNK ? length : SERIAL_WRITE_CHUNK;
        uint16_t sr = irq_save();   /* The interrupt must not make room between the check and wait_on */
        int copied = uart_tx_write(buffer, chunk);
        if (copied == 0) {
            wait_on(&tx_queue);
        }
        irq_restore(sr);
        buffer += copied;
        length -= copied;
    }
}

static const CharDeviceOps serial_ops = {
    .write = serial_write,
    .throttle = uart_rts_off,
    .unthrottle = uart_rts_on
};

static CharDevice serial_device = { .ops = &serial_ops };

/* Not static: uart_isr gives received characters to it */
Console serial_console = { .device = &serial_device };

void serial_tx_space(void) {
    if (tx_queue.head != NULL) {
        wake_up_next(&tx_queue);
    }
}

Console *serial_init(void) {
    uart_init();
    return &serial_console;
}
