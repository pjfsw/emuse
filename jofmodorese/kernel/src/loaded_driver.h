#ifndef _LOADED_DRIVER_H
#define _LOADED_DRIVER_H

#include "arch.h"

// Drivers in files, see driver.h for what a driver looks like. The
// system calls are described in syscall.h. One of them runs at a time.

/* The SYS_LOAD_DEVICE system call */
int k_load_device(REG("d1") const char *name);

/* The SYS_UNLOAD_DEVICE system call */
int k_unload_device(REG("d1") const char *name);

/* The SYS_CONTROL_DEVICE system call */
int k_control_device(REG("d1") const char *name, REG("a1") void *data, REG("d2") int command);

/*
 * An interrupt on DRIVER_INTERRUPT_LEVEL (vectors.asm): ask the drivers
 * whose it is. Returns 1, or 0 if none of them has caused it.
 */
int driver_interrupt(void);

#endif
