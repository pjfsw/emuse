#include "loader.h"
#include "file_system.h"
#include "scheduler.h"
#include "allocator.h"
#include "kstring.h"
#include "errors.h"
#include "string.h"

// The Amiga hunk format, as vlink -bamigahunk writes it (tools/hunkdump.py
// shows a file the same way). All numbers are 32-bit big endian, as the
// 68000's own, so they are read straight into variables.

#define HUNK_CODE           0x3E9
#define HUNK_DATA           0x3EA
#define HUNK_BSS            0x3EB
#define HUNK_RELOC32        0x3EC
#define HUNK_SYMBOL         0x3F0
#define HUNK_DEBUG          0x3F1
#define HUNK_END            0x3F2
#define HUNK_HEADER         0x3F3
#define HUNK_DREL32         0x3F7       // In an executable: the same as HUNK_RELOC32SHORT (vasm -Fhunkexe writes it)
#define HUNK_RELOC32SHORT   0x3FC
#define HUNK_TYPE_MASK      0x3FFFFFFF  // The top bits are memory flags (chip, fast): no meaning here
#define HUNK_SIZE_MASK      0x3FFFFFFF  // Sizes in longs. The top bits again memory flags...
#define HUNK_EXTENDED_FLAGS 0xC0000000  // ...both set: one more long with them follows

#define MAX_HUNKS           16
#define MAX_ARGUMENT_BYTES  1024    // All of argv together: the pointers and the strings

// A program being loaded
typedef struct {
    File *file;
    uint16_t owner;             // The pid of its task: the memory belongs to it
    uint32_t count;             // Number of hunks
    uint8_t *hunks[MAX_HUNKS];
    uint32_t sizes[MAX_HUNKS];  // In bytes
} Program;

/* Read length bytes. Returns 0, or -ENOEXEC if the file ends first */
static int read_exactly(File *file, void *buffer, uint32_t length) {
    int result = file->ops->read(file, buffer, length);
    if (result < 0) {
        return result;
    }
    return (result == (int)length) ? 0 : -ENOEXEC;     // Cut short: not a whole hunk file
}

static int read_long(File *file, uint32_t *value) {
    return read_exactly(file, value, 4);
}

static int skip(File *file, uint32_t length) {
    int result = file->ops->seek(file, file->position + length);
    return (result < 0) ? result : 0;
}

/* Add value to the 32-bit number at bytes, byte by byte: it may be at an odd address */
static void add_to_long(uint8_t *bytes, uint32_t value) {
    uint32_t number = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
                      ((uint32_t)bytes[2] << 8) | bytes[3];
    number += value;
    bytes[0] = (uint8_t)(number >> 24);
    bytes[1] = (uint8_t)(number >> 16);
    bytes[2] = (uint8_t)(number >> 8);
    bytes[3] = (uint8_t)number;
}

/*
 * The header: the number of hunks and their sizes. Allocates each hunk,
 * filled with zeros: BSS hunks stay that way, and so does the end of a
 * CODE or DATA hunk that is longer in memory than in the file.
 */
static int read_header(Program *program) {
    File *file = program->file;
    uint32_t value;
    int result = read_long(file, &value);
    if ((result < 0) || (value != HUNK_HEADER)) {
        return -ENOEXEC;
    }
    uint32_t libraries, table_size, first, last;
    if ((read_long(file, &libraries) < 0) || (libraries != 0) ||    // Resident libraries: not supported
        (read_long(file, &table_size) < 0) || (read_long(file, &first) < 0) ||
        (read_long(file, &last) < 0) || (first != 0) || (last < first) || ((last - first) >= MAX_HUNKS)) {
        return -ENOEXEC;
    }
    program->count = last - first + 1;
    for (uint32_t i = 0; i < program->count; i++) {
        if (read_long(file, &value) < 0) {
            return -ENOEXEC;
        }
        if ((value & HUNK_EXTENDED_FLAGS) == HUNK_EXTENDED_FLAGS) {
            uint32_t flags;
            if (read_long(file, &flags) < 0) {
                return -ENOEXEC;
            }
        }
        uint32_t size = (value & HUNK_SIZE_MASK) * 4;
        uint8_t *hunk = allocate_for_task((size > 0) ? size : 4, program->owner);
        if (hunk == NULL) {
            return -ENOMEM;     // What was allocated goes with the task
        }
        memset(hunk, 0, size);  // In assembly: a program can have hundreds of KB of BSS
        program->hunks[i] = hunk;
        program->sizes[i] = size;
    }
    return 0;
}

/*
 * A RELOC32 (or RELOC32SHORT, with 16-bit numbers) block for hunk: lists
 * of offsets in it, per target hunk. Each offset holds a 32-bit address
 * relative to the start of the target, which becomes absolute.
 */
static int relocate(Program *program, uint32_t hunk, bool short_form) {
    File *file = program->file;
    while (true) {
        uint32_t count, target;
        uint16_t word;
        int result;
        if (short_form) {
            result = read_exactly(file, &word, 2);
            count = word;
        } else {
            result = read_long(file, &count);
        }
        if (result < 0) {
            return result;
        }
        if (count == 0) {
            break;
        }
        if (short_form) {
            result = read_exactly(file, &word, 2);
            target = word;
        } else {
            result = read_long(file, &target);
        }
        if ((result < 0) || (target >= program->count)) {
            return -ENOEXEC;
        }
        for (uint32_t i = 0; i < count; i++) {
            uint32_t offset;
            if (short_form) {
                result = read_exactly(file, &word, 2);
                offset = word;
            } else {
                result = read_long(file, &offset);
            }
            if ((result < 0) || ((offset + 4) > program->sizes[hunk])) {
                return -ENOEXEC;
            }
            add_to_long(program->hunks[hunk] + offset, (uint32_t)program->hunks[target]);
        }
    }
    if (short_form && ((file->position & 2) != 0)) {
        return skip(file, 2);   // Padded to a whole long
    }
    return 0;
}

/* The hunks after the header, until the end of the file */
static int read_hunks(Program *program) {
    File *file = program->file;
    int hunk = -1;              // The hunk being read, -1 before the first
    while (true) {
        uint32_t type;
        int result = file->ops->read(file, &type, 4);
        if (result == 0) {
            break;              // The end of the file
        }
        if (result != 4) {
            return (result < 0) ? result : -ENOEXEC;
        }
        uint32_t count;
        switch (type & HUNK_TYPE_MASK) {
        case HUNK_CODE:
        case HUNK_DATA:
            hunk++;
            if (((uint32_t)hunk >= program->count) || (read_long(file, &count) < 0) ||
                ((count * 4) > program->sizes[hunk])) {
                return -ENOEXEC;
            }
            result = read_exactly(file, program->hunks[hunk], count * 4);
            break;
        case HUNK_BSS:
            hunk++;
            if (((uint32_t)hunk >= program->count) || (read_long(file, &count) < 0)) {
                return -ENOEXEC;
            }
            result = 0;         // Already zeros
            break;
        case HUNK_RELOC32:
        case HUNK_RELOC32SHORT:
        case HUNK_DREL32:
            if (hunk < 0) {
                return -ENOEXEC;
            }
            result = relocate(program, hunk, ((type & HUNK_TYPE_MASK) != HUNK_RELOC32));
            break;
        case HUNK_SYMBOL:
            // Name length in longs, the name and a value, until a length of 0
            while (((result = read_long(file, &count)) == 0) && (count != 0)) {
                result = skip(file, (count + 1) * 4);
                if (result < 0) {
                    break;
                }
            }
            break;
        case HUNK_DEBUG:
            result = read_long(file, &count);
            if (result == 0) {
                result = skip(file, count * 4);
            }
            break;
        case HUNK_END:
            result = 0;
            break;
        default:
            return -ENOEXEC;    // Not a hunk type for an executable
        }
        if (result < 0) {
            return result;
        }
    }
    return (((uint32_t)(hunk + 1)) == program->count) ? 0 : -ENOEXEC;     // All hunks there?
}

/* The last name in path, the task's name: "SD0:bin/hello.exe" gives "hello.exe" */
static const char *base_name(const char *path) {
    const char *name = path;
    for (const char *p = path; *p != '\0'; p++) {
        if ((*p == '/') || (*p == ':')) {
            name = p + 1;
        }
    }
    return name;
}

/*
 * Copy argv (NULL-terminated) into one block owned by owner: the pointer
 * array, then the strings it points to. The program gets this as its
 * argv. Returns the number of words, or -E2BIG or -ENOMEM.
 */
static int copy_arguments(char *const argv[], uint16_t owner, char ***copy) {
    // First pass: how many words, and how many bytes they take
    int words = 0;
    uint32_t string_bytes = 0;
    for (; argv[words] != NULL; words++) {
        string_bytes += kstrlen(argv[words]) + 1;
    }
    uint32_t size = ((words + 1) * sizeof(char *)) + string_bytes;
    if (size > MAX_ARGUMENT_BYTES) {
        return -E2BIG;
    }
    char **block = allocate_for_task(size, owner);
    if (block == NULL) {
        return -ENOMEM;
    }

    // Second pass: each string after the pointers, and its address in its slot
    char *strings = (char *)&block[words + 1];    // After the words' pointers and the NULL
    for (int i = 0; i < words; i++) {
        uint32_t length = kstrlen(argv[i]) + 1;
        kstrlcpy(strings, argv[i], length);
        block[i] = strings;
        strings += length;
    }
    block[words] = NULL;
    *copy = block;
    return words;
}

/* Open the file at path for loading */
static int open_file(const char *path, File **file) {
    int result = file_open(path, file);
    if (result < 0) {
        return result;
    }
    if ((*file)->is_directory) {
        (*file)->ops->close(*file);
        return -EISDIR;
    }
    return 0;
}

/* Load all of file into memory that belongs to owner, and close it */
static int load_hunks(Program *program, File *file, uint16_t owner) {
    program->file = file;
    program->owner = owner;
    program->count = 0;
    int result = read_header(program);
    if (result == 0) {
        result = read_hunks(program);
    }
    file->ops->close(file);
    return result;
}

int load_file(const char *path, uint16_t owner, void **start, uint32_t *size) {
    File *file;
    int result = open_file(path, &file);
    if (result < 0) {
        return result;
    }
    Program program;
    result = load_hunks(&program, file, owner);
    if (result == 0) {
        *start = program.hunks[0];
        *size = program.sizes[0];
    }
    return result;
}

int k_run(REG("d1") const char *path, REG("a1") char *const argv[]) {
    if ((path == NULL) || (argv == NULL)) {
        return -EINVAL;
    }
    File *file;
    int result = open_file(path, &file);
    if (result < 0) {
        return result;
    }

    Task *task = task_create_stopped(base_name(path));
    if (task == NULL) {
        file->ops->close(file);
        return -EAGAIN;
    }
    Program program;
    result = load_hunks(&program, file, task->id);

    // The words, copied into the program's memory: the caller's may be gone when it reads them
    char **arguments = NULL;
    int argc = 0;
    if (result == 0) {
        argc = copy_arguments(argv, task->id, &arguments);
        if (argc < 0) {
            result = argc;
        }
    }
    if (result < 0) {
        task_discard(task);     // With the memory allocated for it, the copy too
        return result;
    }
    task_start(task, program.hunks[0], argc, (uint32_t)arguments);
    return task->id;
}
