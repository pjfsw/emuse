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
    // Write length bytes at the position. Returns the number written
    int  (*write)(struct File *file, const void *buffer, uint32_t length);
    // Set the position. Returns it, or a negative error code
    int  (*seek)(struct File *file, uint32_t position);
    // Next entry of a directory. Returns 1 for an entry, 0 when there are no more, or -ENOTDIR
    int  (*read_directory)(struct File *file, DirectoryEntry *entry);
    // Find name (one path component) in directory, open it as *result. Returns 0 or -ENOENT
    int  (*lookup)(struct File *directory, const char *name, struct File **result);
    // Free the file. NULL: it is never freed (the console's File, shared by its tasks)
    void (*close)(struct File *file);
} FileOps;

typedef struct File {
    const FileOps *ops;
    uint32_t position;          // Next byte (or directory entry) to read
    uint32_t size;              // In bytes, 0 for directories
    bool     is_directory;
} File;

#endif
