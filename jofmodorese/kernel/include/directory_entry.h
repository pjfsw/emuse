#ifndef _DIRECTORY_ENTRY_H
#define _DIRECTORY_ENTRY_H

#include <stdint.h>
#include <stdbool.h>

#define FILE_NAME_SIZE  64      // Longest name of one path component, with the terminator

// The attributes syssetattributes can change
#define FILE_READ_ONLY  1       // Can not be written, removed or renamed. Only for files
#define FILE_HIDDEN     2       // Not listed by ls

// One entry of a directory, as sysreaddirectory returns it
typedef struct {
    char     name[FILE_NAME_SIZE];
    uint32_t size;              // In bytes, 0 for directories
    bool     is_directory;
    bool     is_hidden;         // Not listed by ls (FAT: the hidden attribute)
    bool     is_read_only;      // Can not be written, removed or renamed. Always false for directories
    uint32_t modified;          // Last change: seconds since 1970 as time.h's time_t, 0 if unknown
} DirectoryEntry;

#endif
