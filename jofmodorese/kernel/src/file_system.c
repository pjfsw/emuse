#include "file_system.h"
#include "errors.h"
#include "fs/fat16.h"
#include "scheduler.h"
#include "kstring.h"
#include "path.h"

#define MAX_VOLUMES         MAX_BLOCK_DEVICES
#define VOLUME_NAME_SIZE    8

// A kind of file system: mount returns -EINVAL if the device does not hold one
typedef struct {
    const char *name;
    int (*mount)(BlockDevice *device, FileSystem **file_system);
} FileSystemType;

static const FileSystemType file_system_types[] = {
    { "fat16", fat16_mount }
};

#define FILE_SYSTEM_TYPE_COUNT (sizeof(file_system_types) / sizeof(file_system_types[0]))

// A mounted file system and the name it is found by
typedef struct {
    char name[VOLUME_NAME_SIZE];
    FileSystem *file_system;
} Volume;

static Volume volumes[MAX_VOLUMES];
static int volume_count;

// A name that stands for a directory, used as a volume: "BIN:edit.exe"
typedef struct {
    const char *name;
    const char *directory;      // "VOLUME:DIRECTORY", without "." and "..", and not another assign
} Assign;

// Fixed for now. Later: changed with an assign command
static const Assign assigns[] = {
    { "BIN", "SD0:bin" },
    { "DEVS", "SD0:devs" },         // Drivers
    { "FONTS", "SD0:fonts" }
};

#define ASSIGN_COUNT (sizeof(assigns) / sizeof(assigns[0]))

static char to_upper(char c) {
    return ((c >= 'a') && (c <= 'z')) ? (c - 'a' + 'A') : c;
}

/* True if the first length characters of text are name, ignoring case */
static bool name_matches(const char *name, const char *text, size_t length) {
    for (size_t i = 0; i < length; i++) {
        if ((name[i] == '\0') || (to_upper(name[i]) != to_upper(text[i]))) {
            return false;
        }
    }
    return (name[length] == '\0');
}

/* The volume called name (length characters, not terminated), or NULL */
static Volume *find_volume(const char *name, size_t length) {
    for (int i = 0; i < volume_count; i++) {
        if (name_matches(volumes[i].name, name, length)) {
            return &volumes[i];
        }
    }
    return NULL;
}

/* The assign called name (length characters, not terminated), or NULL */
static const Assign *find_assign(const char *name, size_t length) {
    for (size_t i = 0; i < ASSIGN_COUNT; i++) {
        if (name_matches(assigns[i].name, name, length)) {
            return &assigns[i];
        }
    }
    return NULL;
}

/* The number of characters before the ':' in path, or all if there is none */
static size_t volume_name_length(const char *path) {
    size_t length = 0;
    while ((path[length] != '\0') && (path[length] != ':')) {
        length++;
    }
    return length;
}

int file_system_mount_all(void) {
    for (int index = 0; index < MAX_BLOCK_DEVICES; index++) {
        BlockDevice *device = block_device_get(index);
        if (device == NULL) {
            break;              // Devices are numbered from 0 without gaps
        }
        for (size_t type = 0; type < FILE_SYSTEM_TYPE_COUNT; type++) {
            FileSystem *file_system;
            if (file_system_types[type].mount(device, &file_system) == 0) {
                Volume *volume = &volumes[volume_count++];
                volume->name[0] = 'S';
                volume->name[1] = 'D';
                volume->name[2] = '0' + index;
                volume->name[3] = '\0';
                volume->file_system = file_system;
                break;
            }
        }
    }
    return volume_count;
}

/*
 * Append name (length characters) to path, which is length_so_far long,
 * with a '/' between them unless path ends with the volume's ':'.
 * Returns the new length, or -ENAMETOOLONG if it does not fit.
 */
static int append_name(char *path, int length_so_far, const char *name, size_t length) {
    if (length >= FILE_NAME_SIZE) {
        return -ENAMETOOLONG;
    }
    if (path[length_so_far - 1] != ':') {
        path[length_so_far++] = '/';
    }
    if ((length_so_far + length) >= PATH_SIZE) {
        return -ENAMETOOLONG;
    }
    for (size_t i = 0; i < length; i++) {
        path[length_so_far++] = name[i];
    }
    return length_so_far;
}

int file_path_normalize(const char *path, char *result) {
    // Where to start: the volume or assign named in path, or the current directory
    const char *start = path;
    size_t start_length = volume_name_length(path);
    const char *rest = path;    // The names to add to that
    bool from_root = true;      // Start in the root of the volume, not in the directory in start
    if (path[start_length] == ':') {
        rest = path + start_length + 1;     // "SD0:x" and "SD0:/x" are the same
    } else {
        start = current->current_directory;
        start_length = volume_name_length(start);
        if (start[start_length] != ':') {
            return -ENOENT;     // No current directory: no volume was mounted
        }
        from_root = (*path == '/');
    }
    Volume *volume = find_volume(start, start_length);
    if (volume == NULL) {
        const Assign *assign = find_assign(start, start_length);
        if (assign == NULL) {
            return -ENOENT;
        }
        start = assign->directory;
        start_length = volume_name_length(start);
        from_root = false;
        volume = find_volume(start, start_length);
        if (volume == NULL) {
            return -ENOENT;     // The assign's volume is not mounted
        }
    }

    // The volume as it is called in the table, so the case is always the same
    int length = 0;
    for (const char *name = volume->name; *name != '\0'; name++) {
        result[length++] = *name;
    }
    result[length++] = ':';
    int root_length = length;
    if (!from_root) {
        // The names of the current directory or the assign first. They
        // are normalized already, so they are copied as they are
        for (const char *name = start + start_length + 1; *name != '\0'; name++) {
            result[length++] = *name;
        }
    }

    // Then the names in path, one at a time
    while (true) {
        while (*rest == '/') {
            rest++;             // Also skips doubled and trailing slashes
        }
        if (*rest == '\0') {
            break;
        }
        size_t name_length = 0;
        while ((rest[name_length] != '\0') && (rest[name_length] != '/')) {
            name_length++;
        }
        if ((name_length == 2) && (rest[0] == '.') && (rest[1] == '.')) {
            // Up one: back to the last '/', or to the root. ".." of the root is the root
            while ((length > root_length) && (result[length - 1] != '/')) {
                length--;
            }
            if (length > root_length) {
                length--;       // The '/' itself
            }
        } else if (!((name_length == 1) && (rest[0] == '.'))) {
            length = append_name(result, length, rest, name_length);
            if (length < 0) {
                return length;
            }
        }
        rest += name_length;
    }
    result[length] = '\0';
    return 0;
}

int file_open(const char *path, File **file) {
    char normalized[PATH_SIZE];
    int result = file_path_normalize(path, normalized);
    if (result < 0) {
        return result;
    }
    const char *colon = normalized;
    while (*colon != ':') {
        colon++;                // Always there after file_path_normalize
    }
    Volume *volume = find_volume(normalized, colon - normalized);

    File *current_file;
    result = volume->file_system->ops->root(volume->file_system, &current_file);
    if (result < 0) {
        return result;
    }

    // Walk the names one at a time, each looked up in the directory before
    // it. There is no "." or ".." left, and no empty names
    const char *rest = colon + 1;
    while (*rest != '\0') {
        size_t length = 0;
        while ((rest[length] != '\0') && (rest[length] != '/')) {
            length++;
        }
        char name[FILE_NAME_SIZE];
        for (size_t i = 0; i < length; i++) {
            name[i] = rest[i];
        }
        name[length] = '\0';
        rest += length;
        if (*rest == '/') {
            rest++;
        }

        File *next;
        if (current_file->is_directory) {
            result = current_file->ops->lookup(current_file, name, &next);
        } else {
            result = -ENOTDIR;  // "FILE.TXT/MORE"
        }
        current_file->ops->close(current_file);    // Done with the parent either way
        if (result < 0) {
            return result;
        }
        current_file = next;
    }
    *file = current_file;
    return 0;
}

int file_open_parent(const char *path, File **directory, char *name) {
    char normalized[PATH_SIZE];
    int result = file_path_normalize(path, normalized);
    if (result < 0) {
        return result;
    }
    // Split it at the last '/', or after the ':': the directory, and the name in it
    char *last = normalized;
    for (char *c = normalized; *c != '\0'; c++) {
        if ((*c == '/') || (*c == ':')) {
            last = c + 1;
        }
    }
    if (*last == '\0') {
        return -EISDIR;         // "SD0:", the root
    }
    kstrlcpy(name, last, FILE_NAME_SIZE);   // Fits: file_path_normalize checked the length
    if (last[-1] == '/') {
        last[-1] = '\0';        // "SD0:DIR/FILE" -> "SD0:DIR"
    } else {
        *last = '\0';           // "SD0:FILE" -> "SD0:"
    }

    result = file_open(normalized, directory);
    if (result < 0) {
        return result;
    }
    if (!(*directory)->is_directory) {
        (*directory)->ops->close(*directory);
        return -ENOTDIR;
    }
    return 0;
}

int file_create(const char *path, File **file) {
    File *directory;
    char name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return result;
    }
    if (directory->ops->create == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->create(directory, name, file);
    }
    directory->ops->close(directory);
    return result;
}

int k_unlink(REG("d1") const char *path) {
    if (path == NULL) {
        return -EINVAL;
    }
    File *directory;
    char name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return result;
    }
    if (directory->ops->unlink == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->unlink(directory, name);
    }
    directory->ops->close(directory);
    return result;
}

int k_make_directory(REG("d1") const char *path) {
    if (path == NULL) {
        return -EINVAL;
    }
    File *file;
    int result = file_open(path, &file);
    if (result == 0) {
        file->ops->close(file);
        return -EEXIST;
    }
    if (result != -ENOENT) {
        return result;
    }
    File *directory;
    char name[FILE_NAME_SIZE];
    result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return result;
    }
    if (directory->ops->make_directory == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->make_directory(directory, name);
    }
    directory->ops->close(directory);
    return result;
}

int k_remove_directory(REG("d1") const char *path) {
    if (path == NULL) {
        return -EINVAL;
    }
    File *directory;
    char name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return (result == -EISDIR) ? -EBUSY : result;   // -EISDIR: the root of a volume
    }
    if (directory->ops->remove_directory == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->remove_directory(directory, name);
    }
    directory->ops->close(directory);
    return result;
}

int k_rename(REG("d1") const char *path, REG("a1") const char *new_path) {
    if ((path == NULL) || (new_path == NULL)) {
        return -EINVAL;
    }
    File *directory;
    File *new_directory;
    char name[FILE_NAME_SIZE];
    char new_name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return (result == -EISDIR) ? -EBUSY : result;   // -EISDIR: the root of a volume
    }
    result = file_open_parent(new_path, &new_directory, new_name);
    if (result < 0) {
        directory->ops->close(directory);
        return (result == -EISDIR) ? -EEXIST : result;
    }
    if (directory->ops != new_directory->ops) {
        result = -EXDEV;        // Different kinds of file systems
    } else if (directory->ops->rename == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->rename(directory, name, new_directory, new_name);
    }
    new_directory->ops->close(new_directory);
    directory->ops->close(directory);
    return result;
}

int k_set_attributes(REG("d1") const char *path, REG("a1") int attributes, REG("d2") int mask) {
    if ((path == NULL) || ((mask & ~(FILE_READ_ONLY | FILE_HIDDEN)) != 0)) {
        return -EINVAL;
    }
    File *directory;
    char name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return result;
    }
    if (directory->ops->set_attributes == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->set_attributes(directory, name, attributes, mask);
    }
    directory->ops->close(directory);
    return result;
}

int k_stat(REG("d1") const char *path, REG("a1") DirectoryEntry *entry) {
    if ((path == NULL) || (entry == NULL)) {
        return -EINVAL;
    }
    File *directory;
    int result = file_open_parent(path, &directory, entry->name);
    if (result == -EISDIR) {
        entry->name[0] = '\0';      // The root of a volume: in no directory, so it has no entry
        entry->size = 0;
        entry->is_directory = true;
        entry->is_hidden = false;
        entry->is_read_only = false;
        entry->modified = 0;
        return 0;
    }
    if (result < 0) {
        return result;
    }
    result = directory->ops->stat(directory, entry->name, entry);
    directory->ops->close(directory);
    return result;
}

int k_set_modified(REG("d1") const char *path, REG("a1") uint32_t modified) {
    if (path == NULL) {
        return -EINVAL;
    }
    File *directory;
    char name[FILE_NAME_SIZE];
    int result = file_open_parent(path, &directory, name);
    if (result < 0) {
        return result;
    }
    if (directory->ops->set_modified == NULL) {
        result = -EROFS;
    } else {
        result = directory->ops->set_modified(directory, name, modified);
    }
    directory->ops->close(directory);
    return result;
}

int k_change_directory(REG("d1") const char *path) {
    if (path == NULL) {
        return -EINVAL;
    }
    char normalized[PATH_SIZE];
    int result = file_path_normalize(path, normalized);
    if (result < 0) {
        return result;
    }
    File *directory;
    result = file_open(normalized, &directory);
    if (result < 0) {
        return result;
    }
    bool is_directory = directory->is_directory;
    directory->ops->close(directory);
    if (!is_directory) {
        return -ENOTDIR;
    }
    kstrlcpy(current->current_directory, normalized, PATH_SIZE);
    return 0;
}

int k_get_current_directory(REG("d1") char *buffer, REG("d2") int size) {
    if ((buffer == NULL) || (size <= 0)) {
        return -EINVAL;
    }
    size_t length = kstrlcpy(buffer, current->current_directory, size);
    if (length >= (size_t)size) {
        return -ERANGE;         // Cut short: buffer too small
    }
    return (int)length;
}
