#ifndef _FILE_SYSTEM_H
#define _FILE_SYSTEM_H

#include "types.h"
#include "file.h"
#include "block_device.h"
#include "arch.h"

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
 * Turn path into an absolute one, "VOLUME:DIRECTORY/FILE", with no
 * ".", "..", doubled or trailing slashes, into result (PATH_SIZE
 * bytes). A path without a volume is taken from the current
 * directory of the current task (see path.h). An assign, "BIN:", is
 * replaced by its directory. Does not check that the names exist.
 * Returns 0, -ENOENT for an unknown volume, or
 * -ENAMETOOLONG.
 */
int file_path_normalize(const char *path, char *result);

/*
 * Open path (see path.h; volume and file names ignore case) as *file.
 * Close it with file->ops->close. Returns 0 or a negative error code:
 * -ENOENT, -ENOTDIR, -ENAMETOOLONG, -ENOMEM, -EIO, or -EBUSY for a file
 * that is open for writing.
 */
int file_open(const char *path, File **file);

/*
 * Open the directory that path is in as *directory, and copy the last
 * name of path into name (FILE_NAME_SIZE bytes): what creating and
 * removing work on. Close it with directory->ops->close. Returns 0,
 * -EISDIR for the root of a volume (it has no name), -ENOTDIR, or an
 * error from file_open.
 */
int file_open_parent(const char *path, File **directory, char *name);

/*
 * Create an empty file at path and open it as *file. It must not exist
 * yet: k_open only calls this when file_open says -ENOENT. Returns 0,
 * -EROFS if its file system can not create files, an error from its
 * create (-EINVAL for a name it can not hold, -ENOSPC), or one from
 * file_open_parent.
 */
int file_create(const char *path, File **file);

/*
 * The SYS_UNLINK system call: remove the file at path. Returns 0,
 * -EISDIR for a directory, -EROFS if its file system can not remove
 * files, or an error from file_open (-ENOENT, -ENOTDIR, ...). Returns
 * -EBUSY for a file that is open, and -EACCES for a read-only one.
 */
int k_unlink(REG("d1") const char *path);

/*
 * The SYS_MAKE_DIRECTORY system call: create the directory path, empty.
 * Returns 0, -EEXIST if a file or directory is there already, -EROFS
 * if its file system can not create directories, an error from its
 * make_directory (-EINVAL, -ENOSPC), or one from file_open_parent.
 */
int k_make_directory(REG("d1") const char *path);

/*
 * The SYS_REMOVE_DIRECTORY system call: remove the directory path,
 * which must be empty. Returns 0, -ENOTEMPTY, -ENOTDIR for a file,
 * -EBUSY if it is open or the root of a volume, -EROFS if its file
 * system can not remove directories, or an error from file_open_parent.
 */
int k_remove_directory(REG("d1") const char *path);

/*
 * The SYS_RENAME system call: give the file or directory path the path
 * new_path, on the same volume. Its contents are not copied. Returns 0,
 * -EEXIST if new_path is there already, -EXDEV if it is on another
 * volume, -EBUSY if path is open or the root of a volume, -EACCES if it
 * is a read-only file, -EINVAL for
 * a directory moved into itself or a name the file system can not
 * hold, -EROFS if its file system can not rename, or an error from
 * file_open_parent for either path.
 */
int k_rename(REG("d1") const char *path, REG("a1") const char *new_path);

/*
 * The SYS_SET_ATTRIBUTES system call: change the attributes in mask
 * (FILE_READ_ONLY, FILE_HIDDEN) of the file or directory path to those
 * in attributes. Returns 0, -EINVAL for other bits in mask, -EISDIR for
 * the root of a volume or to make a directory read-only, -EROFS if its
 * file system can not change them, or an error from file_open_parent.
 */
int k_set_attributes(REG("d1") const char *path, REG("a1") int attributes, REG("d2") int mask);

/*
 * The SYS_STAT system call: fill in entry for the file or directory
 * path, without opening it. The name in it is as in path, "" for the
 * root of a volume. Returns 0, or an error from file_open_parent.
 */
int k_stat(REG("d1") const char *path, REG("a1") DirectoryEntry *entry);

/*
 * The SYS_SET_MODIFIED system call: set the date of the file or
 * directory path to modified, in seconds since 1970. Returns 0, -EISDIR
 * for the root of a volume, -EACCES for a read-only file, -EINVAL for a
 * date its file system can not hold, -EROFS if it can not change them,
 * or an error from file_open_parent.
 */
int k_set_modified(REG("d1") const char *path, REG("a1") uint32_t modified);

/*
 * The SYS_CHANGE_DIRECTORY system call: make path the current
 * directory of the task. Tasks it starts begin there too. Returns 0,
 * -ENOTDIR, or an error from file_open.
 */
int k_change_directory(REG("d1") const char *path);

/*
 * The SYS_GET_CURRENT_DIRECTORY system call: copy the current
 * directory into buffer (size bytes, PATH_SIZE is always enough).
 * Returns its length, or -ERANGE if it did not fit.
 */
int k_get_current_directory(REG("d1") char *buffer, REG("d2") int size);

#endif
