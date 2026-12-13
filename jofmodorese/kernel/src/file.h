#ifndef _FILE_H
#define _FILE_H

#include "types.h"

#define FILE_NAME_SIZE  32      // Longest name of one path component, with the terminator

// One entry of a directory, as read_directory returns it
typedef struct {
    char     name[FILE_NAME_SIZE];
    uint32_t size;              // In bytes, 0 for directories
    bool     is_directory;
} DirectoryEntry;

/*
 * An open file or directory. A file system puts a File first in its
 * own struct, so the ops can cast the File * back to it, and returns
 * it from root and lookup. Nothing outside the file system knows what
 * comes after the File.
 */
struct File;

typedef struct {
    // Read up to length bytes at the position. Returns the number read, 0 at the end, or -EISDIR
    int  (*read)(struct File *file, void *buffer, uint32_t length);
    // Next entry of a directory. Returns 1 for an entry, 0 when there are no more, or -ENOTDIR
    int  (*read_directory)(struct File *file, DirectoryEntry *entry);
    // Find name (one path component) in directory, open it as *result. Returns 0 or -ENOENT
    int  (*lookup)(struct File *directory, const char *name, struct File **result);
    // Free the file
    void (*close)(struct File *file);
} FileOps;

typedef struct File {
    const FileOps *ops;
    uint32_t position;          // Next byte (or directory entry) to read
    uint32_t size;              // In bytes, 0 for directories
    bool     is_directory;
} File;

#endif
