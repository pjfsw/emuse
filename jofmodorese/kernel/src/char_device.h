#ifndef _CHAR_DEVICE_H
#define _CHAR_DEVICE_H

#include "arch.h"
#include "types.h"

/*
 * A character device: something characters are sent to and received
 * from (the UART, later a screen with keyboard, a pty). A driver puts
 * a CharDevice first in its own struct, so the ops can cast the
 * CharDevice * back to the driver's struct.
 */
struct CharDevice;

typedef struct {
    void (*write)(REG("a0") struct CharDevice *device, REG("a1") const char *buffer, REG("d0") int length); /* Output all of it, may wait for room */
    void (*throttle)(REG("a0") struct CharDevice *device);                  /* Input nearly full: stop the sender */
    void (*unthrottle)(REG("a0") struct CharDevice *device);                /* Room again: let the sender go on */
} CharDeviceOps;

typedef struct CharDevice {
    const CharDeviceOps *ops;
} CharDevice;

#endif
