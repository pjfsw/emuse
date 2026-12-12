#ifndef _CONSOLE_H
#define _CONSOLE_H

#include "arch.h"
#include "types.h"
#include "input.h"
#include "char_device.h"
#include "mutex.h"

/*
 * A console is what a task reads keys from and writes text to. The
 * console layer is generic: the input buffer and the waiting are here,
 * the output and the flow control are done by the driver that owns the
 * console (serial now, later a screen driver with several consoles).
 */
typedef struct Console {
    Input input;                /* MUST be first: console_input passes the Console as the Input */
    CharDevice *device;         /* Output and flow control */
    Mutex write_lock;           /* One console_write at a time: output is never mixed */
    bool throttled;             /* throttle called, unthrottle not yet */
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

/*
 * Output through the driver, '\n' is sent as "\r\n". The whole buffer
 * goes out before another task's output can start. Only from task
 * context: waits when the driver has no room.
 */
void console_write(Console *con, const char *buffer, int length);

/* The console of tasks created by the kernel itself (no parent task) */
void console_set_default(Console *con);
Console *console_default(void);

/*
 * The SYS_READ system call: read up to length bytes from file
 * descriptor fd, waiting until at least one is there. For now only
 * STDIN, the console of the task. Returns the number read, -EBADF for
 * another fd or no console, or -EINVAL for a negative length.
 */
int k_read(REG("d1") int fd, REG("a1") char *buffer, REG("d2") int length);

/*
 * The SYS_WRITE system call: write length bytes to file descriptor fd.
 * For now only STDOUT and STDERR, both the console of
 * the task. Returns length, -EBADF for another fd or no console, or
 * -EINVAL for a negative length.
 */
int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length);

#endif
