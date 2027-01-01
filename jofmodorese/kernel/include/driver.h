#ifndef _DRIVER_H
#define _DRIVER_H

#include <types.h>

/*
 * The interface between the kernel and a loaded driver.
 *
 * A driver is a hunk file, as a program, but it has no task of its own:
 * the kernel loads it from DEVS: (SYS_LOAD_DEVICE) and calls its
 * functions. They run in supervisor mode with the rights of the kernel, in
 * the task that made the system call. A bug in a driver can crash
 * everything.
 *
 * A DriverHeader is the first thing in its first hunk. All functions here
 * have their arguments on the stack, as vbcc does by default.
 */

#define DRIVER_MAGIC    0x70FF4E75  // "moveq #-1,d0" and "rts": run as a program, it just exits
#define DRIVER_VERSION  2           // Of this interface. Changed with it: a driver must not call what an older kernel does not have

struct DriverHeader;
struct CharDevice;                  // char_device.h

#define DRIVER_INTERRUPT_LEVEL 4    // The expansion port: the only one that is not taken

/*
 * An InterruptHandler is called for each interrupt on DRIVER_INTERRUPT_LEVEL,
 * which drivers share. It returns 0 if its hardware did not cause it.
 * Otherwise it must make the hardware take the interrupt back, and return 1.
 * It has interrupted a task anywhere, also in the driver, and holds up
 * the timer: it must be short, and can not wait for anything.
 */
typedef int (*InterruptHandler)(void);

/*
 * What a driver can use from the kernel. driver is its own header. Not
 * from an interrupt handler, except add_input: they can wait for another
 * task.
 */
typedef struct KernelFunctions {
    // Memory for the driver, NULL if there is no room. What it has not freed when it is unloaded is freed then
    void *(*allocate)(const struct DriverHeader *driver, size_t size);
    void (*free)(const struct DriverHeader *driver, void *address);

    // Let device override the console's device: it gets what is written to
    // the console. The kernel remembers the one before in
    // device->overridden, for device to pass on to: write, and also
    // throttle and unthrottle, or the keys stop. Returns 0, or -EBUSY if
    // the driver has overridden the console already
    int (*override_console)(const struct DriverHeader *driver, struct CharDevice *device);

    // Put back the device from before. Afterwards nobody is in a function
    // of the driver's device. Done by itself when the driver is unloaded.
    // Returns 0, or -EBUSY if another driver has overridden this one: that
    // one must go first
    int (*restore_console)(const struct DriverHeader *driver);

    // Call handler for each interrupt from now on, or no more with NULL,
    // which is also done when the driver is unloaded. Turn the interrupt
    // on in the hardware after this, and off before it is taken away
    void (*set_interrupt)(const struct DriverHeader *driver, InterruptHandler handler);

    // Give the console input, as if it had been typed: keys, or the answer
    // of a terminal to an ANSI code. All of it together, with no key from
    // elsewhere in between. Returns 0, or -EAGAIN if there is no room, and
    // then none of it was given. This one is also for interrupt handlers
    int (*add_input)(const struct DriverHeader *driver, const char *characters, int count);
} KernelFunctions;

typedef struct DriverHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;              // 0
    const char *name;               // What it is called when it is loaded: "vga.device", the same as its file

    // Find the hardware and set it up. Returns 0, or a negative error
    // code (-ENXIO: not there), and then the driver is removed again.
    // kernel stays valid until stop has returned
    int (*start)(const KernelFunctions *kernel);

    // Before it is removed, with the console restored: turn off the
    // hardware and its interrupt. Nothing may call the driver after this
    void (*stop)(void);

    // A message from a program (SYS_CONTROL_DEVICE). What command and data
    // are is between them. Returns 0 or more, or a negative error code:
    // -EINVAL for a command it does not know
    int (*control)(int command, void *data);
} DriverHeader;

/* In a driver: its own header, made by driver_header.asm */
extern const DriverHeader driver_header;

#endif
