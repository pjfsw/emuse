#ifndef _CONSOLE_H
#define _CONSOLE_H

#include "arch.h"
#include "types.h"
#include "input.h"
#include "char_device.h"
#include "mutex.h"
#include "file.h"

/*
 * A console is what a task reads keys from and writes text to. The
 * console layer is generic: the input buffer and the waiting are here,
 * the output and the flow control are done by the driver that owns the
 * console (serial now, later a screen driver with several consoles).
 * With a screen, the same output is shown there too.
 */
typedef struct Console {
    Input input;                /* MUST be first: console_input passes the Console as the Input */
    CharDevice *device;         /* Output and flow control */
    CharDevice *screen;         // Shows the output too, NULL when it is off. Changed with write_lock held
    Mutex write_lock;           /* One console_write at a time: output is never mixed */
    bool throttled;             /* throttle called, unthrottle not yet */
    File file;                  // fds 0, 1 and 2 of its tasks, see console_file
} Console;

/* Throttle at this many unread characters, unthrottle below the second */
#define CONSOLE_THROTTLE    224
#define CONSOLE_UNTHROTTLE  192

/* A character has been received, called by the driver from its interrupt */
void console_input(REG("a0") Console *con, REG("d0") uint8_t c);

/*
 * Wait until there is input, then read what is available, up to length
 * characters. Enter ('\r') is read as '\n'. Returns the number read.
 * Only from task context
 */
int console_read(Console *con, char *buffer, int length);

/* As console_read, but with the bytes exactly as they came: '\r' stays '\r' */
int console_read_raw(Console *con, char *buffer, int length);

/*
 * Output through the driver, '\n' is sent as "\r\n", and to the screen
 * if it is on, which gets the text as it is. The whole buffer
 * goes out before another task's output can start. Only from task
 * context: waits when the driver has no room.
 */
void console_write(Console *con, const char *buffer, int length);

/* The console of tasks created by the kernel itself (no parent task) */
void console_set_default(Console *con);
Console *console_default(void);

/*
 * The console as a File: reading waits for keys as console_read does,
 * writing is console_write. Shared by all tasks on the console and
 * never closed: it lives as long as the console.
 */
File *console_file(Console *con);

#endif
