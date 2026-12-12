#ifndef _BLOCK_DEVICE_H
#define _BLOCK_DEVICE_H

#include "arch.h"
#include "types.h"

#define SECTOR_SIZE         512
#define MAX_BLOCK_DEVICES   4

struct BlockDevice;

/*
 * The operations of a block device driver. They transfer whole sectors,
 * numbered from 0 on the device, and return 0 or a negative error code.
 * Only from task context: they may wait.
 */
typedef struct {
    /* Read count sectors, starting at sector, into buffer */
    int (*read)(REG("a0") struct BlockDevice *device, REG("d0") uint32_t sector,
                REG("a1") void *buffer, REG("d1") uint32_t count);
    /* Write count sectors from buffer, starting at sector */
    int (*write)(REG("a0") struct BlockDevice *device, REG("d0") uint32_t sector,
                 REG("a1") const void *buffer, REG("d1") uint32_t count);
} BlockDeviceOps;

/*
 * A device that stores sectors: a partition for now. Drivers embed it
 * first in their own struct, as with CharDevice.
 */
typedef struct BlockDevice {
    const BlockDeviceOps *ops;
    uint32_t sector_count;      // Size of the device in sectors
} BlockDevice;

/* Make device available as number index (0, 1, ...). Returns index, or -ENOMEM if the list is full */
int block_device_register(BlockDevice *device);

/* The device with this number, or NULL */
BlockDevice *block_device_get(int index);

/*
 * The SYS_READ_SECTOR system call, for debugging only: read one sector
 * of device number index into buffer. Returns 0, or a negative error code.
 */
int k_read_sector(REG("d1") int index, REG("a1") void *buffer, REG("d2") uint32_t sector);

#endif
