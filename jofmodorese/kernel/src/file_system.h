#ifndef _FILE_SYSTEM_H
#define _FILE_SYSTEM_H

#include "types.h"
#include "file.h"
#include "block_device.h"

/*
 * A mounted file system on a block device. A file system puts a
 * FileSystem first in its own struct, as with File.
 */
struct FileSystem;

typedef struct {
    // Open the root directory of the volume
    int (*root)(struct FileSystem *file_system, File **directory);
} FileSystemOps;

typedef struct FileSystem {
    const FileSystemOps *ops;
    BlockDevice *device;
} FileSystem;

/*
 * Try each file system type on each block device, and make the ones
 * that mount available as volumes SD0:, SD1:, ... after the device
 * number. Returns the number mounted. Called once by init, before any
 * task uses files: the volume list does not change afterwards.
 */
int file_system_mount_all(void);

/*
 * Open path, "VOLUME:DIRECTORY/FILE" (volume names ignore case), as
 * *file. Close it with file->ops->close. Returns 0 or a negative error
 * code: -ENOENT, -ENOTDIR, -ENAMETOOLONG, -EINVAL, -ENOMEM, -EIO.
 */
int file_open(const char *path, File **file);

#endif
