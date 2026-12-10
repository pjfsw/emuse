#include "serial.h"
#include "../scheduler.h"
#include "../irq.h"

/* uart.asm */
void uart_init(void);
int  uart_tx_put(REG("a0") CharDevice *device, REG("d0") uint8_t c);     /* 0 if the buffer is full, interrupts off */
void uart_rts_on(REG("a0") CharDevice *device);
void uart_rts_off(REG("a0") CharDevice *device);

static WaitQueue tx_queue;      /* Tasks waiting for room in the transmit buffer */

/* Only from task context: waits when the transmit buffer is full */
static void serial_putc(REG("a0") CharDevice *device, REG("d0") uint8_t c) {
    uint16_t sr = irq_save();   /* The interrupt must not make room between the check and wait_on */
    while (!uart_tx_put(device, c)) {
        wait_on(&tx_queue);
    }
    irq_restore(sr);
}

static const CharDeviceOps serial_ops = {
    .putc = serial_putc,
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
