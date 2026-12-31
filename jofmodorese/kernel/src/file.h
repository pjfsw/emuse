#ifndef _FILE_H
#define _FILE_H

#include "types.h"
#include "directory_entry.h"    // DirectoryEntry and FILE_NAME_SIZE, shared with user programs

/*
 * An open file or directory. A file system puts a File first in its
 * own struct, so the ops can cast the File * back to it, and returns
 * it from root and lookup. Nothing outside the file system knows what
 * comes after the File.
 *
 * An operation that is NULL is not supported by that kind of file:
 * the file descriptor layer turns it into an error code.
 */
struct File;

typedef struct {
    // Read up to length bytes at the position. Returns the number read, 0 at the end, or -EISDIR
    int  (*read)(struct File *file, void *buffer, uint32_t length);
    // As read, but the bytes exactly as they came. NULL if read does that already: only the console changes them
    int  (*read_raw)(struct File *file, void *buffer, uint32_t length);
    // The number of bytes read can return now without waiting. Only for files that wait: the console
    int  (*input_waiting)(struct File *file);
    // Write length bytes at the position. Returns the number written, or a negative error code
    int  (*write)(struct File *file, const void *buffer, uint32_t length);
    // Let the file, just opened, be written: sets writable. Returns 0, -EACCES for a
    // read-only file, or -EBUSY if it is open elsewhere too. Until it is closed, lookup returns -EBUSY for it
    int  (*open_for_writing)(struct File *file);
    // Make the file empty: size and position 0 (sysopen with O_TRUNC)
    int  (*truncate)(struct File *file);
    // Set the position. Returns it, or a negative error code
    int  (*seek)(struct File *file, uint32_t position);
    // Next entry of a directory. Returns 1 for an entry, 0 when there are no more, or -ENOTDIR
    int  (*read_directory)(struct File *file, DirectoryEntry *entry);
    // Find name (one path component) in directory, open it as *result. Returns 0,
    // -ENOENT, -EBUSY if it is open for writing, or another negative error code
    int  (*lookup)(struct File *directory, const char *name, struct File **result);
    // Create the file name (one path component, not there yet) in directory, empty, and open
    // it as *result. Returns 0, -EINVAL for a name it can not hold, -ENOSPC, or another error
    int  (*create)(struct File *directory, const char *name, struct File **result);
    // Create the directory name (one path component, not there yet) in directory, empty.
    // Returns 0, -EINVAL for a name it can not hold, -ENOSPC, or another error
    int  (*make_directory)(struct File *directory, const char *name);
    // Remove the file name (one path component) from directory, and free its contents.
    // Returns 0, -ENOENT, -EISDIR for a directory, -EACCES for a read-only file, -EBUSY if it is open, or another error
    int  (*unlink)(struct File *directory, const char *name);
    // Remove the directory name (one path component) from directory. It must be empty.
    // Returns 0, -ENOENT, -ENOTDIR for a file, -ENOTEMPTY, -EBUSY if it is open, or another error
    int  (*remove_directory)(struct File *directory, const char *name);
    // Give name in directory the name new_name in new_directory, which has the same ops (one path
    // component each). Returns 0, -ENOENT, -EEXIST if new_name is taken, -EACCES for a read-only file, -EBUSY if it is open, -EXDEV if
    // the directories are on different volumes, -EINVAL for a name it can not hold or a directory moved
    // into itself, or another error
    int  (*rename)(struct File *directory, const char *name, struct File *new_directory, const char *new_name);
    // Change the attributes in mask (FILE_READ_ONLY, FILE_HIDDEN) of name (one path component) in directory
    // to those in attributes. Returns 0, -ENOENT, -EISDIR to make a directory read-only, or another error
    int  (*set_attributes)(struct File *directory, const char *name, int attributes, int mask);
    // Fill in entry for name (one path component) in directory, all but its name. Returns 0, -ENOENT, or another error
    int  (*stat)(struct File *directory, const char *name, DirectoryEntry *entry);
    // Set the date of name (one path component) in directory to modified, seconds since 1970. Returns 0, -ENOENT,
    // -EACCES for a read-only file, -EINVAL for a date it can not hold, or another error
    int  (*set_modified)(struct File *directory, const char *name, uint32_t modified);
    // Finish writes and free the file. Returns 0, or an error from finishing (-EIO).
    // NULL: it is never freed (the console's File, shared by its tasks)
    int  (*close)(struct File *file);
} FileOps;

typedef struct File {
    const FileOps *ops;
    uint32_t position;          // Next byte (or directory entry) to read
    uint32_t size;              // In bytes, 0 for directories
    bool     is_directory;
    bool     writable;          // Opened for writing: sysopen with O_WRONLY or O_RDWR
} File;

#endif
