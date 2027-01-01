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

int console_add_input(Console *con, const char *characters, int count) {
    int result = -EAGAIN;
    uint16_t sr = irq_save();       // The UART interrupt adds characters too
    if ((count >= 0) && (count < (INPUT_BUFFER_SIZE - input_count(&con->input)))) {
        for (int i = 0; i < count; i++) {
            console_input(con, (uint8_t)characters[i]);
        }
        result = 0;
    }
    irq_restore(sr);
    return result;
}

int console_read_raw(Console *con, char *buffer, int length) {
    int count = input_read(&con->input, (uint8_t *)buffer, length);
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

int console_read(Console *con, char *buffer, int length) {
    int count = console_read_raw(con, buffer, length);
    for (int i = 0; i < count; i++) {
        if (buffer[i] == '\r') {
            buffer[i] = '\n';      /* Enter sends '\r', programs see '\n' */
        }
    }
    return count;
}

void console_write(Console *con, const char *buffer, int length) {
    mutex_lock(&con->write_lock);
    con->device->ops->write(con->device, buffer, length);
    mutex_unlock(&con->write_lock);
}

void console_override(Console *con, CharDevice *device) {
    mutex_lock(&con->write_lock);
    device->overridden = con->device;
    con->device = device;           // One write to memory: the UART interrupt sees the old or the new one
    mutex_unlock(&con->write_lock);
}

int console_restore(Console *con, CharDevice *device) {
    int result = -EBUSY;
    mutex_lock(&con->write_lock);
    if (con->device == device) {
        con->device = device->overridden;
        device->overridden = NULL;
        result = 0;
    }
    mutex_unlock(&con->write_lock);
    return result;
}

void console_set_default(Console *con) {
    default_console = con;
}

Console *console_default(void) {
    return default_console;
}

/* The Console that file is part of: the File is not first in Console, so step back by its offset */
static Console *console_of(File *file) {
    return (Console *)((char *)file - offsetof(Console, file));
}

static int console_file_read(File *file, void *buffer, uint32_t length) {
    return console_read(console_of(file), buffer, (int)length);
}

static int console_file_read_raw(File *file, void *buffer, uint32_t length) {
    return console_read_raw(console_of(file), buffer, (int)length);
}

static int console_file_input_waiting(File *file) {
    return input_count(&console_of(file)->input);
}

static int console_file_write(File *file, const void *buffer, uint32_t length) {
    console_write(console_of(file), buffer, (int)length);
    return (int)length;
}

// No seek, read_directory or lookup: not supported. No close: never freed
static const FileOps console_file_ops = {
    .read = console_file_read,
    .read_raw = console_file_read_raw,
    .input_waiting = console_file_input_waiting,
    .write = console_file_write
};

File *console_file(Console *con) {
    // Set up here rather than by each console driver. Setting it again changes nothing
    con->file.ops = &console_file_ops;
    con->file.position = 0;
    con->file.size = 0;
    con->file.is_directory = false;
    con->file.writable = true;
    return &con->file;
}
