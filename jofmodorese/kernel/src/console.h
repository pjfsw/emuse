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

/* Wait for a character, returns 0-255. Only from task context */
int console_getc(Console *con);

/*
 * Output through the driver, '\n' is sent as "\r\n". The whole buffer
 * goes out before another task's output can start. Only from task
 * context: waits when the driver has no room.
 */
void console_write(Console *con, const char *buffer, int length);
void console_putc(Console *con, uint8_t c);
void console_puts(Console *con, const char *s);

/* The console of tasks created by the kernel itself (no parent task) */
void console_set_default(Console *con);
Console *console_default(void);

// The SYS_GETC system call: console_getc on the console of the current task
int k_getc(void);

// Put a char on the tasks console. Ignored if no console attached
void k_putc(REG("d1") int c);

// Put a string on the tasks console. Ignored if no console attached
void k_puts(REG("d1") const char *s);

/*
 * The SYS_WRITE system call: write length bytes to file descriptor fd.
 * For now only STDOUT_FILENO and STDERR_FILENO, both the console of
 * the task. Returns length, or -1 for another fd or no console.
 */
int k_write(REG("d1") int fd, REG("a1") const char *buffer, REG("d2") int length);

#endif
