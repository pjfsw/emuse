#ifndef _FAT16_H
#define _FAT16_H

#include "../file_system.h"

/*
 * Mount the FAT16 file system on device, read-only. Returns 0 and the
 * file system in *file_system, -EINVAL if device does not hold FAT16,
 * or -EIO / -ENOMEM. Only from task context: it reads the device.
 */
int fat16_mount(BlockDevice *device, FileSystem **file_system);

#endif
