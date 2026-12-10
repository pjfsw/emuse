#include "console.h"
#include "scheduler.h"
#include "irq.h"

static Console *default_console;

void console_input(REG("a0") Console *con, REG("d0") uint8_t c) {
    input_add(&con->input, c);
    if (!con->throttled && input_count(&con->input) >= CONSOLE_THROTTLE) {
        con->throttled = true;
        con->device->ops->throttle(con->device);
    }
}

int console_getc(Console *con) {
    int c = input_getc(&con->input);
    if (con->throttled) {
        uint16_t sr = irq_save();   /* console_input must not throttle in between */
        if (con->throttled && input_count(&con->input) < CONSOLE_UNTHROTTLE) {
            con->throttled = false;
            con->device->ops->unthrottle(con->device);
        }
        irq_restore(sr);
    }
    return c;
}

void console_putc(Console *con, uint8_t c) {
    con->device->ops->putc(con->device, c);
}

void console_puts(Console *con, const char *s) {
    while (*s != '\0') {
        con->device->ops->putc(con->device, *s++);
    }
}

void console_set_default(Console *con) {
    default_console = con;
}

Console *console_default(void) {
    return default_console;
}

int k_getc(void) {
    if (current->console == NULL) {
        return -1;              /* The task has no console */
    }
    return console_getc(current->console);
}

void k_putc(REG("d1") int c) {
    if (current->console == NULL) {
        return;                 /* No console: drop it */
    }
    console_putc(current->console, c);
}

void k_puts(REG("d1") const char *s) {
    if (current->console == NULL) {
        return;                 /* No console: drop it */
    }
    console_puts(current->console, s);
}
