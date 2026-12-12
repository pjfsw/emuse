#include "console.h"
#include "scheduler.h"
#include "irq.h"
#include "syscall.h"
#include "errors.h"

static Console *default_console;

void console_input(REG("a0") Console *con, REG("d0") uint8_t c) {
    input_add(&con->input, c);
    if (!con->throttled && input_count(&con->input) >= CONSOLE_THROTTLE) {
        con->throttled = true;
        con->device->ops->throttle(con->device);
    }
}

int console_read(Console *con, char *buffer, int length) {
    int count = input_read(&con->input, (uint8_t *)buffer, length);
    for (int i = 0; i < count; i++) {
        if (buffer[i] == '\r') {
            buffer[i] = '\n';      /* Enter sends '\r', programs see '\n' */
        }
    }
    if (con->throttled) {
        uint16_t sr = irq_save();   /* console_input must not throttle in between */
        if (con->throttled && input_count(&con->input) < CONSOLE_UNTHROTTLE) {
            con->throttled = false;
            con->device->ops->unthrottle(con->device);
        }
        irq_restore(sr);
    }
    return count;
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

void console_set_default(Console *con) {
    default_console = con;
}

Console *console_default(void) {
    return default_console;
}

int k_read(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length) {
    if ((fd != STDIN) || (current->console == NULL)) {
        return -EBADF;
    }
    if (length < 0) {
        return -EINVAL;
    }
    if (length == 0) {
        return 0;               /* Do not wait for nothing */
    }
    return console_read(current->console, buffer, length);
}

int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length) {
    if (((fd != STDOUT) && (fd != STDERR)) || (current->console == NULL)) {
        return -EBADF;
    }
    if (length < 0) {
        return -EINVAL;
    }
    console_write(current->console, buffer, length);
    return length;
}
