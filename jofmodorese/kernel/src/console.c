#include "console.h"
#include "scheduler.h"
#include "irq.h"
#include "kstring.h"
#include "syscall.h"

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

static const char newline[] = "\r\n";

void console_write(Console *con, const char *buffer, int length) {
    CharDevice *device = con->device;
    const char *end = buffer + length;
    const char *start = buffer;     /* Not yet written */
    mutex_lock(&con->write_lock);
    for (const char *p = buffer; p < end; p++) {
        if (*p == '\n') {
            if (p > start) {
                device->ops->write(device, start, p - start);
            }
            device->ops->write(device, newline, 2);
            start = p + 1;
        }
    }
    if (end > start) {
        device->ops->write(device, start, end - start);
    }
    mutex_unlock(&con->write_lock);
}

void console_putc(Console *con, uint8_t c) {
    char character = c;
    console_write(con, &character, 1);
}

void console_puts(Console *con, const char *s) {
    console_write(con, s, kstrlen(s));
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

int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length) {
    if ((fd != STDOUT_FILENO && fd != STDERR_FILENO) || current->console == NULL || length < 0) {
        return -1;
    }
    console_write(current->console, buffer, length);
    return length;
}
